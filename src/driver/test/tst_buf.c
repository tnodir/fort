/* Fort Firewall Driver: Test: Log Buffer */

#include "test.h"

#include "../fortbuf.h"

#define TEST_BUF_COUNT_MIN 1024 /* blocks */

static UINT32 test_buf_fill(PFORT_BUFFER buf, NTSTATUS *status)
{
    UINT32 count = 0;
    PCHAR out;

    /* Each record takes a whole block */
    while (NT_SUCCESS(*status = fort_buffer_prepare(buf, FORT_BUFFER_SIZE, &out, NULL))) {
        ++count;
    }

    return count;
}

static void test_buf_overflow(void)
{
    FORT_BUFFER buf = { 0 };
    fort_buffer_open(&buf);

    NTSTATUS status;

    const UINT32 count = test_buf_fill(&buf, &status);

    assert(status == STATUS_BUFFER_OVERFLOW);
    assert(count >= TEST_BUF_COUNT_MIN);
    assert(buf.overflow_traced);

    /* The overflow is traced once */
    PCHAR out;
    assert(fort_buffer_prepare(&buf, FORT_BUFFER_SIZE, &out, NULL) == STATUS_BUFFER_OVERFLOW);
    assert(buf.overflow_traced);

    /* The client reads a block: traced again on the next overflow */
    static CHAR read_buf[FORT_BUFFER_SIZE];
    FORT_IRP_INFO irp_info = { .irp = NULL };

    assert(fort_buffer_xmove(&buf, &irp_info, read_buf, sizeof(read_buf)) == STATUS_SUCCESS);
    assert(!buf.overflow_traced);

    assert(test_buf_fill(&buf, &status) == 1);
    assert(status == STATUS_BUFFER_OVERFLOW);
    assert(buf.overflow_traced);

    fort_buffer_close(&buf);

    printf("test_buf_overflow: OK\n");
}

typedef struct test_buf_path_lens
{
    UINT16 path_len;
    UINT16 inherit_path_len;
} TEST_BUF_PATH_LENS;

/* Writes the connection's entry, returns its paths' lengths read back */
static TEST_BUF_PATH_LENS test_buf_conn_write_read(PFORT_CONF_META_CONN conn,
        const FORT_BUFFER_CONN_WRITE_TYPE log_type, PFORT_CONF_META_CONN read_conn)
{
    FORT_BUFFER buf = { 0 };
    fort_buffer_open(&buf);

    FORT_IRP_INFO irp_info = { .irp = NULL };
    assert(fort_buffer_conn_write(&buf, conn, &irp_info, log_type) == STATUS_SUCCESS);

    static CHAR read_buf[FORT_BUFFER_SIZE];
    assert(fort_buffer_xmove(&buf, &irp_info, read_buf, sizeof(read_buf)) == STATUS_SUCCESS);

    TEST_BUF_PATH_LENS lens = { 0 };

    if (log_type == FORT_BUFFER_CONN_WRITE_CONN) {
        fort_log_conn_header_read(read_buf, read_conn, &lens.path_len, &lens.inherit_path_len);
    } else {
        FORT_LOG_PROC_NEW_HEADER header;
        fort_log_proc_new_header_read(read_buf, &header);

        lens.path_len = header.proc.path_len;
        lens.inherit_path_len = header.inherit_path_len;

        read_conn->app.data.app_id = header.app_id;
        read_conn->process_id = header.proc.process_id;
    }

    fort_buffer_close(&buf);

    return lens;
}

static void test_buf_conn_proc_path(void)
{
    const FORT_APP_PATH path = { .len = 4, .buffer = L"ab" };
    const FORT_APP_PATH real_path = { .len = 6, .buffer = L"abc" };

    FORT_CONF_META_CONN conn = {
        .inherited = TRUE,
        .app.data.app_id = 3,
        .process_id = 5,
        .path = path,
        .real_path = real_path,
    };
    FORT_CONF_META_CONN read_conn = { 0 };
    TEST_BUF_PATH_LENS lens;

    /* The CONN of a not logged process has the paths */
    lens = test_buf_conn_write_read(&conn, FORT_BUFFER_CONN_WRITE_CONN, &read_conn);
    assert(lens.path_len == real_path.len);
    assert(lens.inherit_path_len == path.len);
    assert(!read_conn.proc_logged);

    /* The CONN of a logged process goes without the paths */
    conn.proc_logged = TRUE;
    lens = test_buf_conn_write_read(&conn, FORT_BUFFER_CONN_WRITE_CONN, &read_conn);
    assert(lens.path_len == 0);
    assert(lens.inherit_path_len == 0);
    assert(read_conn.proc_logged);

    /* The PROC_NEW has the paths and the Program */
    lens = test_buf_conn_write_read(&conn, FORT_BUFFER_CONN_WRITE_PROC_NEW, &read_conn);
    assert(lens.path_len == real_path.len);
    assert(lens.inherit_path_len == path.len);
    assert(read_conn.app.data.app_id == conn.app.data.app_id);
    assert(read_conn.process_id == conn.process_id);

    printf("test_buf_conn_proc_path: OK\n");
}

static void test_buf_flush(void)
{
    const FORT_APP_PATH path = { .len = 6, .buffer = L"abc" };
    const FORT_LOG_PROC_SIGN_HEADER header = { .proc = { .path_len = path.len, .process_id = 5 } };

    FORT_BUFFER buf = { 0 };
    fort_buffer_open(&buf);

    /* The client waits for the logs */
    static CHAR read_buf[FORT_BUFFER_SIZE];
    IRP irp = { 0 };
    FORT_IRP_INFO irp_info = { .irp = &irp };
    assert(fort_buffer_xmove(&buf, &irp_info, read_buf, sizeof(read_buf)) == STATUS_PENDING);

    /* Nothing to give */
    FORT_IRP_INFO flush_info = { .irp = NULL };
    fort_buffer_flush(&buf, &flush_info);
    assert(flush_info.irp == NULL);
    assert(buf.irp == &irp);

    /* The written log waits for the flush */
    assert(fort_buffer_proc_sign_write(&buf, NULL, &header, &path) == STATUS_SUCCESS);
    assert(buf.irp == &irp);

    fort_buffer_flush(&buf, &flush_info);
    assert(buf.irp == NULL);
    assert(flush_info.irp == &irp);
    assert(flush_info.info == FORT_LOG_PROC_SIGN_SIZE(path.len));
    assert(fort_log_type(read_buf) == FORT_LOG_TYPE_PROC_SIGN);

    /* The caller has the IRP: its next log is kept for the next read */
    assert(fort_buffer_proc_sign_write(&buf, &flush_info, &header, &path) == STATUS_SUCCESS);
    fort_buffer_flush(&buf, &flush_info);
    assert(flush_info.info == FORT_LOG_PROC_SIGN_SIZE(path.len));
    assert(buf.data_head != NULL);

    fort_buffer_close(&buf);

    printf("test_buf_flush: OK\n");
}

static void test_buf_proc_start_exit(void)
{
    const FORT_APP_PATH path = { .len = 6, .buffer = L"abc" };
    const FORT_LOG_PROC_START_HEADER header = {
        .parent_process_id = 7,
        .create_time = 0x1122334455667788LL,
        .proc = {
            .path_len = path.len,
            .process_id = 5,
        },
    };

    FORT_BUFFER buf = { 0 };
    fort_buffer_open(&buf);

    assert(fort_buffer_proc_start_write(&buf, NULL, &header, &path) == STATUS_SUCCESS);
    assert(fort_buffer_proc_pid_write(&buf, NULL, FORT_LOG_TYPE_PROC_EXIT, header.proc.process_id)
            == STATUS_SUCCESS);

    static CHAR read_buf[FORT_BUFFER_SIZE];
    FORT_IRP_INFO irp_info = { .irp = NULL };
    assert(fort_buffer_xmove(&buf, &irp_info, read_buf, sizeof(read_buf)) == STATUS_SUCCESS);

    /* The PROC_START has the process's tree and path */
    const char *p = read_buf;
    assert(fort_log_type(p) == FORT_LOG_TYPE_PROC_START);

    FORT_LOG_PROC_START_HEADER read_header;
    fort_log_proc_start_header_read(p, &read_header);
    assert(read_header.proc.path_len == path.len);
    assert(read_header.proc.process_id == header.proc.process_id);
    assert(read_header.parent_process_id == header.parent_process_id);
    assert(read_header.create_time == header.create_time);
    assert(memcmp(p + FORT_LOG_PROC_START_HEADER_SIZE, path.buffer, path.len) == 0);

    /* The PROC_EXIT follows */
    p += FORT_LOG_PROC_START_SIZE(path.len);
    assert(fort_log_type(p) == FORT_LOG_TYPE_PROC_EXIT);

    UINT32 pid = 0;
    fort_log_proc_pid_read(p, &pid);
    assert(pid == header.proc.process_id);

    fort_buffer_close(&buf);

    printf("test_buf_proc_start_exit: OK\n");
}

static void test_buf_conn_kept(void)
{
    const FORT_APP_PATH real_path = { .len = 6, .buffer = L"abc" };

    FORT_CONF_META_CONN conn = {
        .inbound = TRUE,
        .proxied = TRUE,
        .proxy_relay = TRUE,
        .reason = FORT_CONN_REASON_ASK_PENDING,
        .ip_proto = 6,
        .proxy_id = 0x56,
        .rule_id = 0xABCD,
        .country = 0x1234,
        .act.blocked = TRUE,
        .act.zone_id = 0x78,
        .process_id = 5,
        .flow_id = 7,
        .real_path = real_path,
    };

    const FORT_BUFFER_CONN_LOG conn_log = fort_buffer_conn_keep_log(&conn);
    const UINT32 len = conn_log.len;
    assert(len == FORT_LOG_CONN_SIZE(real_path.len, 0, /*isIPv6=*/FALSE));

    static CHAR kept_buf[FORT_BUFFER_SIZE];
    fort_buffer_conn_keep(kept_buf, &conn, &conn_log);

    FORT_BUFFER buf = { 0 };
    fort_buffer_open(&buf);

    /* The kept CONN is written with its decision's reason */
    assert(fort_buffer_conn_kept_write(&buf, kept_buf, len, FORT_CONN_REASON_ASK_TIMEOUT)
            == STATUS_SUCCESS);

    static CHAR read_buf[FORT_BUFFER_SIZE];
    FORT_IRP_INFO irp_info = { .irp = NULL };
    assert(fort_buffer_xmove(&buf, &irp_info, read_buf, sizeof(read_buf)) == STATUS_SUCCESS);
    assert(irp_info.info == len);

    FORT_CONF_META_CONN read_conn = { 0 };
    UINT16 path_len, inherit_path_len;
    fort_log_conn_header_read(read_buf, &read_conn, &path_len, &inherit_path_len);
    assert(read_conn.reason == FORT_CONN_REASON_ASK_TIMEOUT);
    assert(read_conn.ip_proto == conn.ip_proto);
    assert(read_conn.country == conn.country);
    assert(read_conn.rule_id == conn.rule_id);
    assert(read_conn.act.zone_id == conn.act.zone_id);
    assert(read_conn.proxy_id == conn.proxy_id);
    assert(read_conn.proxied);
    assert(read_conn.proxy_relay);
    assert(read_conn.inbound);
    assert(read_conn.act.blocked);
    assert(read_conn.process_id == conn.process_id);
    assert(read_conn.flow_id == conn.flow_id);
    assert(path_len == real_path.len);
    assert(inherit_path_len == 0);

    /* The kept CONN stays as is */
    FORT_CONF_META_CONN kept_conn = { 0 };
    fort_log_conn_header_read(kept_buf, &kept_conn, &path_len, &inherit_path_len);
    assert(kept_conn.reason == FORT_CONN_REASON_ASK_PENDING);

    fort_buffer_close(&buf);

    printf("test_buf_conn_kept: OK\n");
}

static void tst_buf_main(void)
{
    test_buf_overflow();
    test_buf_conn_proc_path();
    test_buf_flush();
    test_buf_proc_start_exit();
    test_buf_conn_kept();
}
