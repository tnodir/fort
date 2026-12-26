/* Fort Firewall Driver: Test: Utilities */

#include "test.h"

#include "../common/fortcmnutl.h"
#include "../fortutl.h"

static void test_utl_ascii(void)
{
#define TEST_DATA     L"TEsT Йц"
#define TEST_DATA_LEN sizeof(TEST_DATA)

    UNICODE_STRING src;
    src.Length = TEST_DATA_LEN;
    src.MaximumLength = TEST_DATA_LEN;
    src.Buffer = TEST_DATA;

    WCHAR buffer[TEST_DATA_LEN / sizeof(WCHAR)];

    UNICODE_STRING dst;
    dst.Length = sizeof(buffer);
    dst.MaximumLength = sizeof(buffer);
    dst.Buffer = buffer;

    fort_ascii_downcase(&dst, &src);

    assert(RtlCompareMemory(dst.Buffer, L"test Йц", TEST_DATA_LEN) == TEST_DATA_LEN);

#undef TEST_DATA
}

static BOOL test_utl_command_line_arg_find(
        PCWSTR commandLine, size_t len, PCWSTR argName, PUNICODE_STRING value)
{
    UNICODE_STRING cmd;
    cmd.Length = (USHORT) (len * sizeof(WCHAR));
    cmd.MaximumLength = cmd.Length;
    cmd.Buffer = (PWSTR) commandLine;

    UNICODE_STRING arg;
    RtlInitUnicodeString(&arg, argName);

    return fort_command_line_arg(&cmd, &arg, value);
}

static BOOL test_utl_command_line_arg_equal(PCUNICODE_STRING value, PCWSTR text)
{
    const size_t size = wcslen(text) * sizeof(WCHAR);

    return value->Length == size && RtlCompareMemory(value->Buffer, text, size) == size;
}

static void test_utl_command_line_arg(void)
{
#define TEST_CMD L"svchost.exe -k netsvcs -s Schedule -p"

    UNICODE_STRING value;

    /* The value in the middle */
    assert(test_utl_command_line_arg_find(TEST_CMD, wcslen(TEST_CMD), L"-s ", &value));
    assert(test_utl_command_line_arg_equal(&value, L"Schedule"));

    /* The value at the end */
    assert(test_utl_command_line_arg_find(TEST_CMD, wcslen(TEST_CMD), L"-p", &value));
    assert(test_utl_command_line_arg_equal(&value, L""));

    assert(test_utl_command_line_arg_find(TEST_CMD, wcslen(TEST_CMD), L"-k ", &value));
    assert(test_utl_command_line_arg_equal(&value, L"netsvcs"));

    /* The length cuts the value */
    assert(test_utl_command_line_arg_find(
            TEST_CMD, wcslen(L"svchost.exe -k netsvcs -s Sche"), L"-s ", &value));
    assert(test_utl_command_line_arg_equal(&value, L"Sche"));

    /* The argument is past the length */
    assert(!test_utl_command_line_arg_find(
            TEST_CMD, wcslen(L"svchost.exe -k netsvcs -s"), L"-s ", &value));

    /* No argument */
    assert(!test_utl_command_line_arg_find(TEST_CMD, wcslen(TEST_CMD), L"-x ", &value));

    printf("test_utl_command_line_arg: OK\n");

#undef TEST_CMD
}

static void test_utl_path_check(PCFORT_APP_PATH path, PCWSTR expected)
{
    const size_t size = wcslen(expected) * sizeof(WCHAR);
    assert(path->len == size);
    /* with the terminating zero */
    assert(memcmp(path->buffer, expected, size + sizeof(WCHAR)) == 0);
}

static void test_utl_path_mup(PCWSTR text, PCWSTR expected)
{
    WCHAR buffer[128];
    wcscpy_s(buffer, ARRAYSIZE(buffer), text);

    FORT_APP_PATH path = {
        .len = (UINT16) (wcslen(text) * sizeof(WCHAR)),
        .buffer = buffer,
    };

    const BOOL adjusted = fort_path_mup_adjust(&path);
    assert(adjusted == (text != expected));

    test_utl_path_check(&path, expected);
}

static void test_utl_path_mup_adjust(void)
{
    test_utl_path_mup(
            L"\\device\\mup\\server\\share\\dir\\app.exe", L"\\\\server\\share\\dir\\app.exe");

    /* Not changed */
    const PCWSTR paths[] = {
        L"",
        L"\\device\\harddiskvolume1\\dir\\app.exe",
        L"\\device\\mupx\\server\\share\\app.exe",
        L"c:\\device\\mup\\server\\app.exe",
        L"\\\\server\\share\\app.exe",
        L"\\device\\mup",
        L"\\device\\mup\\",
    };

    for (int i = 0; i < ARRAYSIZE(paths); ++i) {
        test_utl_path_mup(paths[i], paths[i]);
    }

    printf("test_utl_path_mup_adjust: OK\n");
}

/* The connection's path by the process's UNC one */
static void test_utl_path_drive_adjust(void)
{
    const FORT_APP_PATH unc_path = { .len = 3 * sizeof(WCHAR), .buffer = L"\\\\s" };

    WCHAR buffer[] = L"\\Device\\Mup\\Server\\Share\\Dir\\App.exe";

    FORT_APP_PATH path = {
        .len = sizeof(buffer) - sizeof(WCHAR),
        .buffer = buffer,
    };

    fort_path_drive_adjust(&path, fort_path_drive_get(&unc_path));

    test_utl_path_check(&path, L"\\\\Server\\Share\\Dir\\App.exe");

    printf("test_utl_path_drive_adjust: OK\n");
}

static void test_utl_bits(void)
{
    const UINT32 v = fort_bits_duplicate16(0x5555);
    printf("test_utl_bits: v=%x\n", v);
    assert(v == 0x33333333);
}

static void test_utl_ip6_mapped(void)
{
    const UINT32 ip4 = 0xC0A80105;
    const UCHAR data[16] = { [10] = 0xFF, [11] = 0xFF, [12] = 192, [13] = 168, [14] = 1, [15] = 5 };

    ip6_addr_t ip6 = fort_ip4_mapped_ip6(ip4);
    assert(memcmp(ip6.data, data, sizeof(data)) == 0);
    assert(fort_ip6_is_mapped(&ip6));
    assert(fort_ip6_mapped_ip4(&ip6) == ip4);

    ip6.addr16[0] = 0x20;
    assert(!fort_ip6_is_mapped(&ip6)); /* not of ::/64 */

    const ip6_addr_t any = { 0 };
    assert(!fort_ip6_is_mapped(&any));
    assert(fort_ip6_mapped_ip4(&any) == 0);

    printf("test_utl_ip6_mapped: OK\n");
}

static void test_utl_ip6_unmap_conn(void)
{
    const UINT32 local_ip4 = 0xC0A80105;
    const UINT32 remote_ip4 = 0x01010101;

    /* A dual-stack socket's connect */
    const FORT_CONF_META_CONN mapped_conn = {
        .isIPv6 = TRUE,
        .flow_ip6 = TRUE,
        .local_ip.v6 = fort_ip4_mapped_ip6(local_ip4),
        .remote_ip.v6 = fort_ip4_mapped_ip6(remote_ip4),
    };

    FORT_CONF_META_CONN conn = mapped_conn;
    fort_ip6_unmap_conn(&conn, &conn.remote_ip);
    assert(!conn.isIPv6);
    assert(conn.flow_ip6); /* the socket is still IPv6 */
    assert(conn.local_ip.v4 == local_ip4);
    assert(conn.remote_ip.v4 == remote_ip4);

    /* ... the IPv4 one isn't changed */
    fort_ip6_unmap_conn(&conn, &conn.remote_ip);
    assert(!conn.isIPv6);
    assert(conn.local_ip.v4 == local_ip4);
    assert(conn.remote_ip.v4 == remote_ip4);

    /* ... of the unspecified local address */
    conn = mapped_conn;
    conn.local_ip = (ip_addr_t) { 0 };
    fort_ip6_unmap_conn(&conn, &conn.remote_ip);
    assert(!conn.isIPv6);
    assert(conn.local_ip.v4 == 0);
    assert(conn.remote_ip.v4 == remote_ip4);

    /* ... of the explicit local address on Windows 7: IPv4 in the first 4 bytes */
    conn.isIPv6 = TRUE;
    conn.local_ip.v6 = (ip6_addr_t) { .data = { 192, 168, 1, 5 } };
    conn.remote_ip = mapped_conn.remote_ip;
    fort_ip6_unmap_conn(&conn, &conn.remote_ip);
    assert(!conn.isIPv6);
    assert(conn.local_ip.v4 == local_ip4);
    assert(conn.remote_ip.v4 == remote_ip4);

    /* The UDP socket's bind: no remote address */
    conn = mapped_conn;
    conn.remote_ip = (ip_addr_t) { 0 };
    fort_ip6_unmap_conn(&conn, &conn.local_ip);
    assert(!conn.isIPv6);
    assert(conn.local_ip.v4 == local_ip4);
    assert(conn.remote_ip.v4 == 0);

    /* The native IPv6 */
    const FORT_CONF_META_CONN ip6_conn = {
        .isIPv6 = TRUE,
        .flow_ip6 = TRUE,
        .local_ip.v6 = { .data = { 0x20, 0x01, [15] = 1 } },
        .remote_ip.v6 = { .data = { 0x20, 0x01, [15] = 2 } },
    };

    conn = ip6_conn;
    fort_ip6_unmap_conn(&conn, &conn.remote_ip);
    assert(conn.isIPv6);
    assert(fort_ip6_cmp(&conn.local_ip.v6, &ip6_conn.local_ip.v6) == 0);
    assert(fort_ip6_cmp(&conn.remote_ip.v6, &ip6_conn.remote_ip.v6) == 0);

    printf("test_utl_ip6_unmap_conn: OK\n");
}

static void tst_utl_main(void)
{
    test_utl_ascii();
    test_utl_command_line_arg();
    test_utl_path_mup_adjust();
    test_utl_path_drive_adjust();
    test_utl_bits();
    test_utl_ip6_mapped();
    test_utl_ip6_unmap_conn();
}
