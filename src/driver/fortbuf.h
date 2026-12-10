#ifndef FORTBUF_H
#define FORTBUF_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "common/fortlog.h"

typedef enum FORT_BUFFER_CONN_WRITE_TYPE {
    FORT_BUFFER_CONN_WRITE_APP = 0,
    FORT_BUFFER_CONN_WRITE_CONN,
    FORT_BUFFER_CONN_WRITE_PROC_NEW,
} FORT_BUFFER_CONN_WRITE_TYPE;

typedef struct fort_buffer_conn_log
{
    UINT32 len;

    FORT_APP_PATH path;
    FORT_APP_PATH inherit_path;
} FORT_BUFFER_CONN_LOG, *PFORT_BUFFER_CONN_LOG;

typedef const FORT_BUFFER_CONN_LOG *PCFORT_BUFFER_CONN_LOG;

typedef struct fort_buffer_data
{
    struct fort_buffer_data *next;

    UINT32 top;
    CHAR p[FORT_BUFFER_SIZE];
} FORT_BUFFER_DATA, *PFORT_BUFFER_DATA;

typedef struct fort_buffer
{
    BOOLEAN overflow_traced; /* the overflow is traced once, till the client reads the logs */

    PFORT_BUFFER_DATA data_head;
    PFORT_BUFFER_DATA data_tail; /* last is current */
    PFORT_BUFFER_DATA data_free;

    PIRP irp; /* pending */
    PCHAR out;
    ULONG out_len;
    UINT32 out_top;

    UINT32 data_count; /* allocated data blocks */

    KSPIN_LOCK lock;
} FORT_BUFFER, *PFORT_BUFFER;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_buffer_open(PFORT_BUFFER buf);

FORT_API void fort_buffer_close(PFORT_BUFFER buf);

FORT_API void fort_buffer_clear(PFORT_BUFFER buf);

FORT_API NTSTATUS fort_buffer_prepare(
        PFORT_BUFFER buf, UINT32 len, PCHAR *out, PFORT_IRP_INFO irp_info);

FORT_API NTSTATUS fort_buffer_conn_write(PFORT_BUFFER buf, PCFORT_CONF_META_CONN conn,
        PFORT_IRP_INFO irp_info, const FORT_BUFFER_CONN_WRITE_TYPE log_type);

/* The CONN kept to be written later, e.g. with its decision's reason */
FORT_API FORT_BUFFER_CONN_LOG fort_buffer_conn_keep_log(PCFORT_CONF_META_CONN conn);

FORT_API void fort_buffer_conn_keep(
        char *p, PCFORT_CONF_META_CONN conn, PCFORT_BUFFER_CONN_LOG conn_log);

FORT_API NTSTATUS fort_buffer_system_time_write_locked(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, INT64 unix_time, BOOL system_time_changed);

FORT_API NTSTATUS fort_buffer_proc_start_write(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info,
        PCFORT_LOG_PROC_START_HEADER header, PCFORT_APP_PATH path);

FORT_API NTSTATUS fort_buffer_proc_sign_write(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info,
        PCFORT_LOG_PROC_SIGN_HEADER header, PCFORT_APP_PATH path);

/* The PROC_KILL or PROC_EXIT */
FORT_API NTSTATUS fort_buffer_proc_pid_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, UINT32 type, UINT32 pid);

FORT_API NTSTATUS fort_buffer_flow_closed_write(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PCFORT_FLOW_STAT flow_stat);

FORT_API NTSTATUS fort_buffer_pending_decided_write(PFORT_BUFFER buf, UINT64 flow_id);

/* The CONN kept by fort_buffer_conn_keep(), with its decision's reason */
FORT_API NTSTATUS fort_buffer_conn_kept_write(
        PFORT_BUFFER buf, const char *kept, UINT32 len, UCHAR reason);

FORT_API NTSTATUS fort_buffer_xmove(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, PVOID out, ULONG out_len);

FORT_API void fort_buffer_irp_complete(PFORT_IRP_INFO irp_info, NTSTATUS status);

FORT_API void fort_buffer_flush_pending(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info);

/* Gives the written logs to the client at once, not by the timer: the caller completes the IRP */
FORT_API void fort_buffer_flush(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTBUF_H
