/* Fort Firewall Log Buffer */

#include "fortbuf.h"

#include "fortdbg.h"
#include "fortdev.h"
#include "forttrace.h"
#include "fortutl.h"

#define FORT_BUFFER_POOL_TAG 'BwfF'

#define FORT_BUFFER_DATA_COUNT_MAX 1024 /* ~16 MB of not read logs */

static PFORT_BUFFER_DATA fort_buffer_data_new(PFORT_BUFFER buf)
{
    PFORT_BUFFER_DATA data = buf->data_free;

    if (data != NULL) {
        buf->data_free = data->next;
    } else if (buf->data_count < FORT_BUFFER_DATA_COUNT_MAX) {
        data = fort_mem_alloc(sizeof(FORT_BUFFER_DATA), FORT_BUFFER_POOL_TAG);

        if (data != NULL) {
            ++buf->data_count;
        }
    }

    return data;
}

static void fort_buffer_data_del(PFORT_BUFFER_DATA data)
{
    while (data != NULL) {
        PFORT_BUFFER_DATA next = data->next;
        fort_mem_free(data, FORT_BUFFER_POOL_TAG);
        data = next;
    }
}

static PFORT_BUFFER_DATA fort_buffer_data_alloc(PFORT_BUFFER buf, UINT32 len)
{
    PFORT_BUFFER_DATA data = buf->data_tail;

    if (data == NULL || len > FORT_BUFFER_SIZE - data->top) {
        if (len > FORT_BUFFER_SIZE)
            return NULL;

        PFORT_BUFFER_DATA new_data = fort_buffer_data_new(buf);
        if (new_data == NULL)
            return NULL;

        new_data->top = 0;
        new_data->next = NULL;

        if (data == NULL) {
            buf->data_head = new_data;
        } else {
            data->next = new_data;
        }

        buf->data_tail = new_data;

        data = new_data;
    }

    return data;
}

static void fort_buffer_data_shift(PFORT_BUFFER buf)
{
    PFORT_BUFFER_DATA data = buf->data_head;

    buf->data_head = data->next;

    if (data->next == NULL) {
        buf->data_tail = NULL;
    }

    data->next = buf->data_free;
    buf->data_free = data;

    /* The client reads the logs again */
    buf->overflow_traced = FALSE;
}

FORT_API void fort_buffer_open(PFORT_BUFFER buf)
{
    KeInitializeSpinLock(&buf->lock);
}

FORT_API void fort_buffer_close(PFORT_BUFFER buf)
{
    fort_buffer_data_del(buf->data_head);
    fort_buffer_data_del(buf->data_free);
}

FORT_API void fort_buffer_clear(PFORT_BUFFER buf)
{
    FORT_IRP_INFO irp_info = { .irp = NULL };

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &lock_queue);

    fort_buffer_close(buf);

    buf->data_head = NULL;
    buf->data_tail = NULL;
    buf->data_free = NULL;
    buf->data_count = 0;
    buf->overflow_traced = FALSE;

    /* Detach the pending IRP */
    irp_info.irp = buf->irp;
    buf->irp = NULL;
    buf->out_len = 0;
    buf->out_top = 0;

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    fort_buffer_irp_complete(&irp_info, STATUS_CANCELLED);
}

static void fort_buffer_flush_pending_out(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, UINT32 out_top)
{
    if (irp_info == NULL)
        return;

    if (irp_info->irp == NULL) {
        irp_info->irp = buf->irp;
        buf->irp = NULL;

        irp_info->info = out_top;

        buf->out_top = 0;
        buf->out_len = 0;
    }
}

inline static BOOL fort_buffer_prepare_pending(
        PFORT_BUFFER buf, UINT32 len, PCHAR *out, PFORT_IRP_INFO irp_info)
{
    const ULONG out_len = buf->out_len;
    if (out_len == 0)
        return FALSE;

    UINT32 out_top = buf->out_top;
    const UINT32 new_top = out_top + len;

    const INT32 free_len = (INT32) out_len - (INT32) new_top;

    /* Use the pending buffer? */
    const BOOL use_buffer = (free_len >= 0);
    if (use_buffer) {
        *out = buf->out + out_top;

        buf->out_top = new_top;
        out_top = new_top;
    }

    /* Flush logs? */
    const BOOL flush_logs = (free_len < FORT_LOG_TIME_SIZE);
    if (flush_logs) {
        fort_buffer_flush_pending_out(buf, irp_info, out_top);
    }

    return use_buffer;
}

inline static void fort_buffer_trace_overflow(PFORT_BUFFER buf)
{
    if (buf->overflow_traced)
        return;

    buf->overflow_traced = TRUE;

    LOG("Buffer overflow: count=%d\n", buf->data_count);
    TRACE(FORT_BUFFER_OVERFLOW, STATUS_BUFFER_OVERFLOW, buf->data_count, 0);
}

inline static NTSTATUS fort_buffer_prepare_new(PFORT_BUFFER buf, UINT32 len, PCHAR *out)
{
    PFORT_BUFFER_DATA data = fort_buffer_data_alloc(buf, len);
    if (data == NULL) {
        /* The client doesn't read the logs */
        if (buf->data_count >= FORT_BUFFER_DATA_COUNT_MAX) {
            fort_buffer_trace_overflow(buf);
            return STATUS_BUFFER_OVERFLOW;
        }

        LOG("Buffer OOM: len=%d\n", len);
        TRACE(FORT_BUFFER_OOM, STATUS_INSUFFICIENT_RESOURCES, len, 0);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    *out = data->p + data->top;
    data->top += len;

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_buffer_prepare(
        PFORT_BUFFER buf, UINT32 len, PCHAR *out, PFORT_IRP_INFO irp_info)
{
    /* Check a pending buffer */
    if (buf->data_head == NULL) {
        if (fort_buffer_prepare_pending(buf, len, out, irp_info))
            return STATUS_SUCCESS;
    }

    return fort_buffer_prepare_new(buf, len, out);
}

inline static FORT_APP_PATH fort_buffer_log_path(FORT_APP_PATH log_path)
{
    if (log_path.len > FORT_LOG_PATH_MAX) {
        log_path.len = 0; /* drop too long path */
    }

    return log_path;
}

inline static FORT_APP_PATH fort_buffer_empty_path(void)
{
    const FORT_APP_PATH empty_path = { 0 };
    return empty_path;
}

/* The CONN of a logged process goes without the paths: they are of its PROC_NEW */
inline static BOOL fort_buffer_conn_paths_of_proc(
        PCFORT_CONF_META_CONN conn, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    return log_type == FORT_BUFFER_CONN_WRITE_CONN && conn->proc_logged;
}

inline static FORT_APP_PATH fort_buffer_conn_write_path(
        PCFORT_CONF_META_CONN conn, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    if (fort_buffer_conn_paths_of_proc(conn, log_type)) {
        return fort_buffer_empty_path();
    }

    return fort_buffer_log_path(
            (log_type == FORT_BUFFER_CONN_WRITE_APP) ? conn->path : conn->real_path);
}

/* The inherited process's name, by which the connection's app is found */
inline static FORT_APP_PATH fort_buffer_conn_write_inherit_path(
        PCFORT_CONF_META_CONN conn, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    if (!conn->inherited || fort_buffer_conn_paths_of_proc(conn, log_type)) {
        return fort_buffer_empty_path();
    }

    return fort_buffer_log_path(conn->path);
}

inline static UINT32 fort_buffer_conn_write_len(PCFORT_CONF_META_CONN conn, const UINT32 path_len,
        const UINT32 inherit_path_len, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    switch (log_type) {
    case FORT_BUFFER_CONN_WRITE_APP:
        return FORT_LOG_APP_SIZE(path_len);
    case FORT_BUFFER_CONN_WRITE_CONN:
        return FORT_LOG_CONN_SIZE(path_len, inherit_path_len, conn->isIPv6);
    case FORT_BUFFER_CONN_WRITE_PROC_NEW:
        return FORT_LOG_PROC_NEW_SIZE(path_len, inherit_path_len);
    default:
        return 0;
    }
}

static FORT_BUFFER_CONN_LOG fort_buffer_conn_log(
        PCFORT_CONF_META_CONN conn, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    FORT_BUFFER_CONN_LOG log = {
        .path = fort_buffer_conn_write_path(conn, log_type),
        .inherit_path = fort_buffer_conn_write_inherit_path(conn, log_type),
    };

    log.len = fort_buffer_conn_write_len(conn, log.path.len, log.inherit_path.len, log_type);

    return log;
}

FORT_API NTSTATUS fort_buffer_conn_write(PFORT_BUFFER buf, PCFORT_CONF_META_CONN conn,
        PFORT_IRP_INFO irp_info, const FORT_BUFFER_CONN_WRITE_TYPE log_type)
{
    NTSTATUS status;

    const FORT_BUFFER_CONN_LOG log = fort_buffer_conn_log(conn, log_type);
    if (log.len == 0)
        return STATUS_INVALID_PARAMETER;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &lock_queue);
    {
        PCHAR out;
        status = fort_buffer_prepare(buf, log.len, &out, irp_info);

        if (NT_SUCCESS(status)) {
            switch (log_type) {
            case FORT_BUFFER_CONN_WRITE_APP: {
                fort_log_app_write(out, conn->app.data.flags, conn->process_id, &log.path);
            } break;
            case FORT_BUFFER_CONN_WRITE_CONN: {
                fort_log_conn_write(out, conn, &log.path, &log.inherit_path);
            } break;
            case FORT_BUFFER_CONN_WRITE_PROC_NEW: {
                fort_log_proc_new_write(out, conn, &log.path, &log.inherit_path);
            } break;
            }
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return status;
}

FORT_API FORT_BUFFER_CONN_LOG fort_buffer_conn_keep_log(PCFORT_CONF_META_CONN conn)
{
    return fort_buffer_conn_log(conn, FORT_BUFFER_CONN_WRITE_CONN);
}

FORT_API void fort_buffer_conn_keep(
        char *p, PCFORT_CONF_META_CONN conn, PCFORT_BUFFER_CONN_LOG conn_log)
{
    fort_log_conn_write(p, conn, &conn_log->path, &conn_log->inherit_path);
}

FORT_API NTSTATUS fort_buffer_system_time_write_locked(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, INT64 unix_time, BOOL system_time_changed)
{
    PCHAR out;
    const NTSTATUS status = fort_buffer_prepare(buf, FORT_LOG_TIME_SIZE, &out, irp_info);

    if (NT_SUCCESS(status)) {
        fort_log_time_write(out, unix_time, system_time_changed);
    }

    return status;
}

typedef void FORT_BUFFER_ENTRY_WRITE_FUNC(char *p, const void *arg);

typedef struct fort_buffer_entry
{
    UINT32 len;
    FORT_BUFFER_ENTRY_WRITE_FUNC *write_func;
    const void *arg; /* of write_func */
} FORT_BUFFER_ENTRY, *PFORT_BUFFER_ENTRY;

typedef const FORT_BUFFER_ENTRY *PCFORT_BUFFER_ENTRY;

static NTSTATUS fort_buffer_entry_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PCFORT_BUFFER_ENTRY entry)
{
    NTSTATUS status;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &lock_queue);
    {
        PCHAR out;
        status = fort_buffer_prepare(buf, entry->len, &out, irp_info);

        if (NT_SUCCESS(status)) {
            entry->write_func(out, entry->arg);
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return status;
}

/* The process's record of the header and the path */
typedef struct fort_buffer_proc_path_arg
{
    UINT32 len;
    FORT_BUFFER_ENTRY_WRITE_FUNC *write_func;
    const void *header;
    PCFORT_APP_PATH path;
} FORT_BUFFER_PROC_PATH_ARG, *PFORT_BUFFER_PROC_PATH_ARG;

typedef const FORT_BUFFER_PROC_PATH_ARG *PCFORT_BUFFER_PROC_PATH_ARG;

static void fort_buffer_proc_start_entry_write(char *p, const void *arg)
{
    PCFORT_BUFFER_PROC_PATH_ARG ppa = arg;

    fort_log_proc_start_write(p, ppa->header, ppa->path);
}

static void fort_buffer_proc_sign_entry_write(char *p, const void *arg)
{
    PCFORT_BUFFER_PROC_PATH_ARG ppa = arg;

    fort_log_proc_sign_write(p, ppa->header, ppa->path);
}

static NTSTATUS fort_buffer_proc_path_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PCFORT_BUFFER_PROC_PATH_ARG ppa)
{
    const FORT_BUFFER_ENTRY entry = {
        .len = ppa->len,
        .write_func = ppa->write_func,
        .arg = ppa,
    };

    return fort_buffer_entry_write(buf, irp_info, &entry);
}

FORT_API NTSTATUS fort_buffer_proc_start_write(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info,
        PCFORT_LOG_PROC_START_HEADER header, PCFORT_APP_PATH path)
{
    const FORT_BUFFER_PROC_PATH_ARG ppa = { .len = FORT_LOG_PROC_START_SIZE(path->len),
        .write_func = &fort_buffer_proc_start_entry_write,
        .header = header,
        .path = path };

    return fort_buffer_proc_path_write(buf, irp_info, &ppa);
}

FORT_API NTSTATUS fort_buffer_proc_sign_write(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info,
        PCFORT_LOG_PROC_SIGN_HEADER header, PCFORT_APP_PATH path)
{
    const FORT_BUFFER_PROC_PATH_ARG ppa = { .len = FORT_LOG_PROC_SIGN_SIZE(path->len),
        .write_func = &fort_buffer_proc_sign_entry_write,
        .header = header,
        .path = path };

    return fort_buffer_proc_path_write(buf, irp_info, &ppa);
}

typedef struct fort_buffer_proc_pid_arg
{
    UINT32 type;
    UINT32 pid;
} FORT_BUFFER_PROC_PID_ARG, *PFORT_BUFFER_PROC_PID_ARG;

typedef const FORT_BUFFER_PROC_PID_ARG *PCFORT_BUFFER_PROC_PID_ARG;

static void fort_buffer_proc_pid_entry_write(char *p, const void *arg)
{
    PCFORT_BUFFER_PROC_PID_ARG ppa = arg;

    fort_log_proc_pid_write(p, ppa->type, ppa->pid);
}

FORT_API NTSTATUS fort_buffer_proc_pid_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, UINT32 type, UINT32 pid)
{
    const FORT_BUFFER_PROC_PID_ARG ppa = {
        .type = type,
        .pid = pid,
    };

    const FORT_BUFFER_ENTRY entry = {
        .len = FORT_LOG_PROC_PID_SIZE,
        .write_func = &fort_buffer_proc_pid_entry_write,
        .arg = &ppa,
    };

    return fort_buffer_entry_write(buf, irp_info, &entry);
}

static void fort_buffer_flow_closed_entry_write(char *p, const void *arg)
{
    fort_log_flow_closed_write(p, arg);
}

FORT_API NTSTATUS fort_buffer_flow_closed_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PCFORT_FLOW_STAT flow_stat)
{
    const FORT_BUFFER_ENTRY entry = {
        .len = FORT_LOG_FLOW_CLOSED_SIZE,
        .write_func = &fort_buffer_flow_closed_entry_write,
        .arg = flow_stat,
    };

    return fort_buffer_entry_write(buf, irp_info, &entry);
}

static void fort_buffer_pending_decided_entry_write(char *p, const void *arg)
{
    fort_log_pending_decided_write(p, *(const UINT64 *) arg);
}

FORT_API NTSTATUS fort_buffer_pending_decided_write(PFORT_BUFFER buf, UINT64 flow_id)
{
    const FORT_BUFFER_ENTRY entry = {
        .len = FORT_LOG_PENDING_DECIDED_SIZE,
        .write_func = &fort_buffer_pending_decided_entry_write,
        .arg = &flow_id,
    };

    return fort_buffer_entry_write(buf, /*irp_info=*/NULL, &entry);
}

typedef struct fort_buffer_conn_kept_arg
{
    UCHAR reason;
    UINT32 len;
    const char *kept;
} FORT_BUFFER_CONN_KEPT_ARG, *PFORT_BUFFER_CONN_KEPT_ARG;

typedef const FORT_BUFFER_CONN_KEPT_ARG *PCFORT_BUFFER_CONN_KEPT_ARG;

static void fort_buffer_conn_kept_entry_write(char *p, const void *arg)
{
    PCFORT_BUFFER_CONN_KEPT_ARG cka = arg;

    RtlCopyMemory(p, cka->kept, cka->len);

    fort_log_conn_reason_write(p, cka->reason);
}

FORT_API NTSTATUS fort_buffer_conn_kept_write(
        PFORT_BUFFER buf, const char *kept, UINT32 len, UCHAR reason)
{
    const FORT_BUFFER_CONN_KEPT_ARG cka = {
        .reason = reason,
        .len = len,
        .kept = kept,
    };

    const FORT_BUFFER_ENTRY entry = {
        .len = len,
        .write_func = &fort_buffer_conn_kept_entry_write,
        .arg = &cka,
    };

    return fort_buffer_entry_write(buf, /*irp_info=*/NULL, &entry);
}

inline static NTSTATUS fort_buffer_cancel_pending(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    NTSTATUS status = STATUS_NOT_FOUND;

    irp_info->info = 0;

    /* Cancel routines are called at IRQL = DISPATCH_LEVEL */

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLockAtDpcLevel(&buf->lock, &lock_queue);
    if (irp_info->irp == buf->irp) {
        buf->irp = NULL;
        buf->out_len = 0;

        status = STATUS_CANCELLED;

        if (buf->out_top != 0) {
            irp_info->info = buf->out_top;
            buf->out_top = 0;

            status = STATUS_SUCCESS;
        }
    }
    KeReleaseInStackQueuedSpinLockFromDpcLevel(&lock_queue);

    return status;
}

static void fort_device_cancel_pending(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    /* Already called: IoAcquireCancelSpinLock(irp->CancelIrql); */

    FORT_CHECK_STACK(FORT_DEVICE_CANCEL_PENDING);

    FORT_IRP_INFO irp_info = { .irp = irp };

    const NTSTATUS status = fort_buffer_cancel_pending(&fort_device()->buffer, &irp_info);

    IoSetCancelRoutine(irp, NULL);
    IoReleaseCancelSpinLock(irp->CancelIrql); /* before IoCompleteRequest()! */

    if (status != STATUS_NOT_FOUND) {
        fort_request_complete_info(&irp_info, status);
    }
}

inline static NTSTATUS fort_buffer_xmove_locked_empty(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PVOID out, ULONG out_len)
{
    if (buf->out_len != 0)
        return STATUS_UNSUCCESSFUL; /* collision */

    PIRP irp = irp_info->irp;

    /* The cancel routine waits for the buffer's lock to find the IRP */
    IoSetCancelRoutine(irp, &fort_device_cancel_pending);

    if (irp->Cancel && IoSetCancelRoutine(irp, NULL) != NULL)
        return STATUS_CANCELLED;

    IoMarkIrpPending(irp);

    buf->irp = irp;
    buf->out = out;
    buf->out_len = out_len;
    buf->out_top = 0;

    return STATUS_PENDING;
}

static NTSTATUS fort_buffer_xmove_locked(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PVOID out, ULONG out_len)
{
    PFORT_BUFFER_DATA data = buf->data_head;
    const UINT32 buf_top = (data ? data->top : 0);

    irp_info->info = buf_top;

    if (buf_top == 0) {
        return fort_buffer_xmove_locked_empty(buf, irp_info, out, out_len);
    }

    if (out_len < buf_top)
        return STATUS_BUFFER_TOO_SMALL;

    RtlCopyMemory(out, data->p, buf_top);

    fort_buffer_data_shift(buf);

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_buffer_xmove(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PVOID out, ULONG out_len)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &lock_queue);

    const NTSTATUS status = fort_buffer_xmove_locked(buf, irp_info, out, out_len);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return status;
}

/* The pending IRP taken by the buffer's write or flush */
FORT_API void fort_buffer_irp_complete(PFORT_IRP_INFO irp_info, NTSTATUS status)
{
    PIRP irp = irp_info->irp;
    if (irp == NULL)
        return;

    fort_irp_set_cancel_routine(irp, NULL);

    fort_request_complete_info(irp_info, status);
}

FORT_API void fort_buffer_flush_pending(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    UINT32 out_top = buf->out_top;

    /* Move data from buffer to pending */
    if (out_top == 0 && buf->out_len != 0) {
        PFORT_BUFFER_DATA data = buf->data_head;

        out_top = (data ? data->top : 0);

        if (out_top != 0) {
            RtlCopyMemory(buf->out, data->p, out_top);

            fort_buffer_data_shift(buf);
        }
    }

    if (out_top != 0) {
        fort_buffer_flush_pending_out(buf, irp_info, out_top);
    }
}

FORT_API void fort_buffer_flush(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    /* The pending IRP is already taken by the caller's write */
    if (irp_info->irp != NULL)
        return;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &lock_queue);
    {
        fort_buffer_flush_pending(buf, irp_info);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);
}
