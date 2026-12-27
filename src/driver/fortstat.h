#ifndef FORTSTAT_H
#define FORTSTAT_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "forttds.h"

/* The flows are found by their IDs: on Windows 7 and by the user-mode tests */
#if defined(FORT_WIN7_COMPAT) || !defined(FORT_DRIVER)
#    define FORT_STAT_FLOW_FIND
#endif

#define FORT_STATUS_FLOW_BLOCK STATUS_NOT_SAME_DEVICE
#define FORT_STATUS_FLOW_SKIP  STATUS_DEVICE_DATA_ERROR

/* Synchronize with tommy_hashdyn_node! */
typedef struct fort_stat_proc
{
    struct fort_stat_proc *next;
    struct fort_stat_proc *prev;

    union {
#if defined(_WIN64)
        FORT_TRAF traf;
#else
        UINT32 process_id;
#endif
        void *data; /* tommy_hashdyn_node::data */
    };

    tommy_key_t proc_hash; /* tommy_hashdyn_node::index */

#if defined(_WIN64)
    UINT32 process_id;
#else
    FORT_TRAF traf;
#endif

    UINT16 proc_index;

    UINT16 proc_stat : 1;
    UINT16 log_stat : 1;
    UINT16 active : 1;
    UINT16 named : 1; /* PROC_NEW is logged with a ps name */
    UINT16 proc_written : 1; /* PROC_NEW is written to the log */

    UINT32 refcount;

    struct fort_stat_proc *next_active;
} FORT_STAT_PROC, *PFORT_STAT_PROC;

#define FORT_FLOW_SPEED_LIMIT_IN    0x01
#define FORT_FLOW_SPEED_LIMIT_OUT   0x02
#define FORT_FLOW_SPEED_LIMIT_FLAGS (FORT_FLOW_SPEED_LIMIT_IN | FORT_FLOW_SPEED_LIMIT_OUT)
#define FORT_FLOW_ASK_ALLOWED       0x04 /* allowed once by the user, instead of Ask to Connect */
#define FORT_FLOW_CONTEXT_REMOVED   0x08
#define FORT_FLOW_TCP               0x10
#define FORT_FLOW_IP6               0x20
#define FORT_FLOW_INBOUND           0x40
#define FORT_FLOW_DELETED           0x80 /* removed from the flows' map */
#define FORT_FLOW_CONN_LOGGED       0x0100 /* the flow's CONN is logged */
#define FORT_FLOW_TRAF_PENDING      0x0200 /* in the stat's list of the flows to flush */
#define FORT_FLOW_SENT_BY_PROC      0x0400 /* the System's flow of the process sending it */
#define FORT_FLOW_PROXIED           0x0800 /* the program's flow to the relay: not counted */
#define FORT_FLOW_PROXY_RELAY       0x1000 /* the relay's flow to the proxy of the process */
#define FORT_FLOW_ORIGIN_IP6        0x2000 /* the proxied or relay's flow's origin is IPv6 */
#define FORT_FLOW_REAUTH_ADDED      0x4000 /* added by a reauthorization (Windows 7 only) */
#define FORT_FLOW_PROXY_FLAGS       (FORT_FLOW_PROXIED | FORT_FLOW_PROXY_RELAY)

typedef struct fort_flow_opt
{
    union {
        struct
        {
            UINT16 volatile flags;
            UINT16 proc_index;
        };

        UINT32 v;
    };
} FORT_FLOW_OPT, *PFORT_FLOW_OPT;

/* The proxied or relay's flow's original remote */
typedef struct fort_flow_remote
{
    UCHAR proxy_id; /* the proxied or relay's flow's proxy */

    UINT16 port;

    ip_addr_t ip;
} FORT_FLOW_REMOTE, *PFORT_FLOW_REMOTE;

/* Synchronize with tommy_hashdyn_node! */
typedef struct fort_flow
{
    struct fort_flow *next;
    struct fort_flow *prev;

    union {
#if defined(_WIN64)
        UINT64 flow_id;
#else
        FORT_FLOW_OPT opt;
#endif
        void *data; /* tommy_hashdyn_node::data */
    };

    tommy_key_t flow_hash; /* tommy_hashdyn_node::index */

#if defined(_WIN64)
    FORT_FLOW_OPT opt;
#else
    UINT64 flow_id;
#endif

    FORT_SPEED_LIMIT_IDS speed_limits;
    FORT_SPEED_LIMIT_IDS old_speed_limits; /* the previous queues may have the flow's packets */

    FORT_FLOW_REMOTE origin;

    FORT_TRAF traf; /* since the last flush, regardless of the process's stat */

    struct fort_flow *next_active;
} FORT_FLOW, *PFORT_FLOW;

typedef const FORT_FLOW *PCFORT_FLOW;

typedef enum FORT_FLOW_PROC_LOG_TYPE {
    FORT_FLOW_PROC_LOG_PENDING = 0, /* another connection logs the PROC_NEW */
    FORT_FLOW_PROC_LOG_NEW, /* the connection logs the process's PROC_NEW */
    FORT_FLOW_PROC_LOG_WRITTEN, /* the PROC_NEW is written to the log */
} FORT_FLOW_PROC_LOG_TYPE;

typedef struct fort_flow_assoc
{
    BOOL conn_logged; /* the reauthorized flow's CONN is logged */
    FORT_FLOW_PROC_LOG_TYPE proc_log;
} FORT_FLOW_ASSOC, *PFORT_FLOW_ASSOC;

/* The flow's data kept from its first classify for its reauthorizations */
typedef struct fort_flow_origin
{
    UCHAR data_filled : 1; /* reauth lookup done (cx only) */

    UCHAR proxied : 1; /* the program's connection to the proxy's relay */
    UCHAR redirect_lost : 1; /* likewise, but the relay will drop it: blocked, has no flow */
    UCHAR proxy_relay : 1; /* the relay's connection to the proxy for the sender's process */
    UCHAR remote_ip6 : 1; /* the original remote is IPv6 */

    /* The process sending the System's packets of the flow or the relay's client, else 0 */
    UINT32 sender_process_id;

    FORT_FLOW_REMOTE remote; /* of the proxied or relay's connection */
} FORT_FLOW_ORIGIN, *PFORT_FLOW_ORIGIN;

typedef const FORT_FLOW_ORIGIN *PCFORT_FLOW_ORIGIN;

inline static BOOL fort_flow_origin_kept(PCFORT_FLOW_ORIGIN origin)
{
    return origin->sender_process_id != 0 || origin->proxied;
}

/* The proxied or relay's flow's origin */
inline static BOOL fort_flow_origin_is_proxy(PCFORT_FLOW_ORIGIN origin)
{
    return origin->proxied || origin->proxy_relay;
}

#define FORT_STAT_LOG                 0x01
#define FORT_STAT_SYSTEM_TIME_CHANGED 0x02
#define FORT_STAT_CLOSED              0x10 /* used on driver unloading */

enum FORT_STAT_CALLOUT_ID_TYPE {
    FORT_STAT_CONNECT4_ID = 0,
    FORT_STAT_CONNECT6_ID,
    FORT_STAT_ACCEPT4_ID,
    FORT_STAT_ACCEPT6_ID,
    FORT_STAT_IN_TRANSPORT4_ID,
    FORT_STAT_IN_TRANSPORT6_ID,
    FORT_STAT_OUT_TRANSPORT4_ID,
    FORT_STAT_OUT_TRANSPORT6_ID,
    FORT_STAT_IN_TRANSPORT_DISCARD4_ID,
    FORT_STAT_IN_TRANSPORT_DISCARD6_ID,
    FORT_STAT_IN_IPPACKET_DISCARD4_ID,
    FORT_STAT_IN_IPPACKET_DISCARD6_ID,
    FORT_STAT_CALLOUT_IDS_COUNT,
};

typedef struct fort_stat
{
    UCHAR volatile flags;

    UINT16 proc_active_count;

    LONG volatile flow_closing_count;

    UINT32 flow_active_count; /* the live flows of the active list */

    UINT32 volatile flow_proxy_count; /* the proxied and relay's ones: checked without the lock */

#if defined(FORT_STAT_FLOW_FIND)
    UINT32 volatile flow_reauth_count; /* added by a reauthorization: checked without the lock */
#endif

    UINT32 callout_ids[FORT_STAT_CALLOUT_IDS_COUNT];

    PFORT_STAT_PROC proc_free;
    PFORT_STAT_PROC proc_active;

    PFORT_FLOW flow_free;
    PFORT_FLOW flow_active;

    tommy_arrayof procs;
    tommy_hashdyn procs_map;

    tommy_arrayof flows;
    tommy_hashdyn flows_map;

    LARGE_INTEGER system_time;

    KSPIN_LOCK lock;
} FORT_STAT, *PFORT_STAT;

typedef const FORT_STAT *PCFORT_STAT;

/* The reauthorized connections look up the flows' origins only while the proxied flows live */
inline static BOOL fort_stat_has_proxy_flows(PCFORT_STAT stat)
{
    return stat->flow_proxy_count != 0;
}

#if defined(FORT_STAT_FLOW_FIND)
/* The packets without a flow context look up their flows only while the flows added by
 * a reauthorization live */
inline static BOOL fort_stat_has_reauth_flows(PCFORT_STAT stat)
{
    return stat->flow_reauth_count != 0;
}
#endif

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API UCHAR fort_stat_flags_set(PFORT_STAT stat, UCHAR flags, BOOL on);

FORT_API UCHAR fort_stat_flags(PFORT_STAT stat);

FORT_API UINT16 fort_flow_flags_set(PFORT_FLOW flow, UINT16 flags, BOOL on);

FORT_API UINT16 fort_flow_flags(PFORT_FLOW flow);

FORT_API void fort_stat_open(PFORT_STAT stat);

FORT_API void fort_stat_close_flows(PFORT_STAT stat, BOOL wait_all);

FORT_API void fort_stat_close(PFORT_STAT stat);

FORT_API void fort_stat_log_update(PFORT_STAT stat, BOOL log_stat);

FORT_API NTSTATUS fort_flow_associate(
        PFORT_STAT stat, PCFORT_CONF_META_CONN conn, PFORT_FLOW_ASSOC assoc);

/* The flow allowed once by the user */
FORT_API BOOL fort_flow_ask_allowed(PFORT_STAT stat, UINT64 flow_id);

/* The connection's origin to keep in its flow or pending packet */
FORT_API void fort_flow_conn_origin(PCFORT_CONF_META_CONN conn, PFORT_FLOW_ORIGIN origin);

/* The associated flow's kept origin: FALSE when it has none */
FORT_API BOOL fort_flow_origin(PFORT_STAT stat, UINT64 flow_id, PFORT_FLOW_ORIGIN origin);

FORT_API void fort_flow_proc_written(PFORT_STAT stat, PCFORT_CONF_META_CONN conn);

FORT_API void fort_flow_proc_unlog(PFORT_STAT stat, UINT32 process_id);

/* The flow's CONN isn't written: log it by the next reauthorization */
FORT_API void fort_flow_conn_unlog(PFORT_STAT stat, UINT64 flow_id);

/* The flow's reauthorization is blocked: log its CONN by the next allowed one, ask it again */
FORT_API void fort_flow_reauth_blocked(PFORT_STAT stat, UINT64 flow_id);

/* Returns TRUE, when the deleted flow's CONN is logged: its closing is logged with the bytes
 * not flushed yet */
FORT_API BOOL fort_flow_delete(PFORT_STAT stat, UINT64 flowContext, PFORT_FLOW_STAT flow_stat);

FORT_API BOOL fort_flow_classify(
        PFORT_STAT stat, UINT64 flowContext, UINT32 data_len, BOOL inbound);

#if defined(FORT_STAT_FLOW_FIND)
/* Returns the flow's context, 0 for an unknown flow. The flow may be deleted and its slot reused
 * meanwhile, but the slot's memory lives till the stat's closing */
FORT_API UINT64 fort_flow_find(PFORT_STAT stat, UINT64 flow_id);

/* The same as fort_flow_classify() for the flow found by its ID */
FORT_API BOOL fort_flow_classify_id(PFORT_STAT stat, UINT64 flow_id, UINT32 data_len, BOOL inbound);
#endif

FORT_API void fort_stat_traf_flush(PFORT_STAT stat, UINT16 proc_count, PCHAR out);

/* Writes the bytes of the flow_count live flows of the active list (drops them for a NULL out),
 * frees the deleted flows on the way */
FORT_API void fort_stat_flows_traf_flush(PFORT_STAT stat, UINT32 flow_count, PCHAR out);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTSTAT_H
