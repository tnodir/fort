#ifndef FORTLOG_H
#define FORTLOG_H

#include "common.h"

#include "fortconf.h"
#include "fortdef.h"

#define FORT_BUFFER_SIZE  (16 * 1024 - 64)
#define FORT_LOG_PATH_MAX FORT_CONF_APP_PATH_MAX_SIZE
#define FORT_LOG_ALIGN    4

#define FORT_LOG_FLAG_TYPE_MASK     0x0FF00000
#define FORT_LOG_FLAG_TYPE_MASK_OFF 20
#define FORT_LOG_FLAG_OPT_BLOCKED   0x10000000
#define FORT_LOG_FLAG_OPT_DROPPED   0x20000000
#define FORT_LOG_FLAG_OPT_ALERTED   0x40000000
#define FORT_LOG_FLAG_OPT_MASK      0xF0000000
#define FORT_LOG_FLAG_EX_MASK       (FORT_LOG_FLAG_TYPE_MASK | FORT_LOG_FLAG_OPT_MASK)

#define fort_log_flag_type(type) (((UINT32) (type)) << FORT_LOG_FLAG_TYPE_MASK_OFF)

#define fort_log_type(p)                                                                           \
    ((*((UINT32 *) (p)) & FORT_LOG_FLAG_TYPE_MASK) >> FORT_LOG_FLAG_TYPE_MASK_OFF)

#define FORT_LOG_APP_HEADER_SIZE (2 * sizeof(UINT32))

#define FORT_LOG_APP_SIZE(path_len)                                                                \
    FORT_ALIGN_SIZE(FORT_LOG_APP_HEADER_SIZE + (path_len), FORT_LOG_ALIGN)

#define FORT_IP_ADDR_SIZE(isIPv6) ((isIPv6) ? sizeof(ip6_addr_t) : sizeof(UINT32))

#define FORT_LOG_CONN_HEADER_SIZE(isIPv6) (9 * sizeof(UINT32) + 2 * FORT_IP_ADDR_SIZE(isIPv6))

/* The inherited process's name follows the aligned path */
#define FORT_LOG_CONN_INHERIT_PATH_OFFSET(path_len, isIPv6)                                        \
    (FORT_LOG_CONN_HEADER_SIZE(isIPv6) + FORT_ALIGN_SIZE(path_len, FORT_LOG_ALIGN))

#define FORT_LOG_CONN_SIZE(path_len, inherit_path_len, isIPv6)                                     \
    (FORT_LOG_CONN_INHERIT_PATH_OFFSET(path_len, isIPv6)                                           \
            + FORT_ALIGN_SIZE(inherit_path_len, FORT_LOG_ALIGN))

/* The process's header, which PROC_START, PROC_NEW and PROC_SIGN begin with */
#define FORT_LOG_PROC_HEADER_SIZE (2 * sizeof(UINT32))

typedef struct fort_log_proc_header
{
    UINT16 path_len;
    UINT32 process_id;
} FORT_LOG_PROC_HEADER, *PFORT_LOG_PROC_HEADER;

typedef const FORT_LOG_PROC_HEADER *PCFORT_LOG_PROC_HEADER;

#define FORT_LOG_PROC_START_HEADER_SIZE (FORT_LOG_PROC_HEADER_SIZE + 3 * sizeof(UINT32))

#define FORT_LOG_PROC_START_SIZE(path_len)                                                         \
    (FORT_LOG_PROC_START_HEADER_SIZE + FORT_ALIGN_SIZE(path_len, FORT_LOG_ALIGN))

typedef struct fort_log_proc_start_header
{
    UINT32 parent_process_id;
    INT64 create_time;
    FORT_LOG_PROC_HEADER proc;
} FORT_LOG_PROC_START_HEADER, *PFORT_LOG_PROC_START_HEADER;

typedef const FORT_LOG_PROC_START_HEADER *PCFORT_LOG_PROC_START_HEADER;

#define FORT_LOG_PROC_SIGN_HEADER_SIZE (FORT_LOG_PROC_HEADER_SIZE + 10 * sizeof(UINT32))

#define FORT_LOG_PROC_SIGN_SIZE(path_len)                                                          \
    (FORT_LOG_PROC_SIGN_HEADER_SIZE + FORT_ALIGN_SIZE(path_len, FORT_LOG_ALIGN))

/* The process's image file to be checked by the service */
typedef struct fort_log_proc_sign_header
{
    UCHAR inherited : 1; /* the Program is found by the process's inherited name */
    UINT32 app_id; /* the Program found by the path, which the file is checked for; 0 - none */
    INT64 create_time;
    FORT_LOG_PROC_HEADER proc;
    FORT_PSFILE file;
} FORT_LOG_PROC_SIGN_HEADER, *PFORT_LOG_PROC_SIGN_HEADER;

typedef const FORT_LOG_PROC_SIGN_HEADER *PCFORT_LOG_PROC_SIGN_HEADER;

#define FORT_LOG_PROC_NEW_HEADER_SIZE (FORT_LOG_PROC_HEADER_SIZE + 2 * sizeof(UINT32))

/* The inherited process's name follows the aligned path */
#define FORT_LOG_PROC_NEW_INHERIT_PATH_OFFSET(path_len)                                            \
    (FORT_LOG_PROC_NEW_HEADER_SIZE + FORT_ALIGN_SIZE(path_len, FORT_LOG_ALIGN))

#define FORT_LOG_PROC_NEW_SIZE(path_len, inherit_path_len)                                         \
    (FORT_LOG_PROC_NEW_INHERIT_PATH_OFFSET(path_len)                                               \
            + FORT_ALIGN_SIZE(inherit_path_len, FORT_LOG_ALIGN))

typedef struct fort_log_proc_new_header
{
    UINT16 inherit_path_len;
    UINT32 app_id;
    FORT_LOG_PROC_HEADER proc;
} FORT_LOG_PROC_NEW_HEADER, *PFORT_LOG_PROC_NEW_HEADER;

typedef const FORT_LOG_PROC_NEW_HEADER *PCFORT_LOG_PROC_NEW_HEADER;

#define FORT_LOG_STAT_HEADER_SIZE (sizeof(UINT32))

#define FORT_LOG_STAT_TRAF_SIZE(proc_count) ((proc_count) * sizeof(UINT32) * 3)

#define FORT_LOG_STAT_SIZE(proc_count)                                                             \
    (FORT_LOG_STAT_HEADER_SIZE + FORT_LOG_STAT_TRAF_SIZE(proc_count))

#define FORT_LOG_STAT_BUFFER_PROC_COUNT                                                            \
    ((FORT_BUFFER_SIZE - FORT_LOG_STAT_HEADER_SIZE) / FORT_LOG_STAT_TRAF_SIZE(1))

#define FORT_LOG_TIME_SIZE (sizeof(UINT32) + sizeof(INT64))

/* The log timer writes the TIME and the traffic of its tick */
#define FORT_LOG_TIMER_PERIOD 500 /* msecs */

/* The PROC_KILL and PROC_EXIT of a process */
#define FORT_LOG_PROC_PID_SIZE (sizeof(UINT32) * 2)

#define FORT_LOG_FLOW_STAT_SIZE (sizeof(UINT64) + 2 * sizeof(UINT32))

#define FORT_LOG_FLOW_TRAF_HEADER_SIZE (sizeof(UINT32))

#define FORT_LOG_FLOW_TRAF_SIZE(flow_count)                                                        \
    (FORT_LOG_FLOW_TRAF_HEADER_SIZE + (flow_count) * FORT_LOG_FLOW_STAT_SIZE)

/* A tick's FLOW_TRAF portions are of this count, but the last one: shorter, empty if needed */
#define FORT_LOG_FLOW_TRAF_BUFFER_FLOW_COUNT                                                       \
    ((FORT_BUFFER_SIZE - FORT_LOG_FLOW_TRAF_HEADER_SIZE) / FORT_LOG_FLOW_STAT_SIZE)

#define FORT_LOG_FLOW_CLOSED_SIZE (sizeof(UINT32) + FORT_LOG_FLOW_STAT_SIZE)

/* The asked connection decided by the driver itself: no longer pending */
#define FORT_LOG_PENDING_DECIDED_SIZE (sizeof(UINT32) + sizeof(UINT64))

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_log_app_header_write(
        char *p, const FORT_APP_FLAGS app_flags, UINT32 pid, UINT16 path_len);

FORT_API void fort_log_app_write(
        char *p, const FORT_APP_FLAGS app_flags, UINT32 pid, PCFORT_APP_PATH path);

FORT_API void fort_log_app_header_read(
        const char *p, PFORT_APP_FLAGS app_flags, UINT32 *pid, UINT16 *path_len);

FORT_API void fort_log_conn_header_write(
        char *p, PCFORT_CONF_META_CONN conn, UINT16 path_len, UINT16 inherit_path_len);

FORT_API void fort_log_conn_write(
        char *p, PCFORT_CONF_META_CONN conn, PCFORT_APP_PATH path, PCFORT_APP_PATH inherit_path);

/* The written CONN's reason */
FORT_API void fort_log_conn_reason_write(char *p, UCHAR reason);

FORT_API void fort_log_conn_header_read(
        const char *p, PFORT_CONF_META_CONN conn, UINT16 *path_len, UINT16 *inherit_path_len);

FORT_API void fort_log_proc_start_header_write(char *p, PCFORT_LOG_PROC_START_HEADER header);

FORT_API void fort_log_proc_start_write(
        char *p, PCFORT_LOG_PROC_START_HEADER header, PCFORT_APP_PATH path);

FORT_API void fort_log_proc_start_header_read(const char *p, PFORT_LOG_PROC_START_HEADER header);

FORT_API void fort_log_proc_sign_header_write(char *p, PCFORT_LOG_PROC_SIGN_HEADER header);

FORT_API void fort_log_proc_sign_write(
        char *p, PCFORT_LOG_PROC_SIGN_HEADER header, PCFORT_APP_PATH path);

FORT_API void fort_log_proc_sign_header_read(const char *p, PFORT_LOG_PROC_SIGN_HEADER header);

FORT_API void fort_log_proc_new_header_write(char *p, PCFORT_LOG_PROC_NEW_HEADER header);

FORT_API void fort_log_proc_new_write(
        char *p, PCFORT_CONF_META_CONN conn, PCFORT_APP_PATH path, PCFORT_APP_PATH inherit_path);

FORT_API void fort_log_proc_new_header_read(const char *p, PFORT_LOG_PROC_NEW_HEADER header);

FORT_API void fort_log_stat_traf_header_write(char *p, UINT16 proc_count);

FORT_API void fort_log_stat_traf_header_read(const char *p, UINT16 *proc_count);

FORT_API void fort_log_time_write(char *p, INT64 unix_time, BOOL system_time_changed);

FORT_API void fort_log_time_read(const char *p, INT64 *unix_time, BOOL *system_time_changed);

FORT_API void fort_log_proc_pid_write(char *p, UINT32 type, UINT32 pid);

FORT_API void fort_log_proc_pid_read(const char *p, UINT32 *pid);

FORT_API void fort_log_flow_traf_header_write(char *p, UINT16 flow_count);

FORT_API void fort_log_flow_traf_header_read(const char *p, UINT16 *flow_count);

/* Returns the next flow's output */
FORT_API char *fort_log_flow_stat_write(char *p, PCFORT_FLOW_STAT flow_stat);

FORT_API void fort_log_flow_stat_read(const char *p, PFORT_FLOW_STAT flow_stat);

FORT_API void fort_log_flow_closed_write(char *p, PCFORT_FLOW_STAT flow_stat);

FORT_API void fort_log_flow_closed_read(const char *p, PFORT_FLOW_STAT flow_stat);

FORT_API void fort_log_pending_decided_write(char *p, UINT64 flow_id);

FORT_API void fort_log_pending_decided_read(const char *p, UINT64 *flow_id);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTLOG_H
