#ifndef FORTPKT_PENDING_H
#define FORTPKT_PENDING_H

#include "fortpkt.h"
#include "fortpsname.h"
#include "fortstat.h"

typedef struct fort_pending_packet
{
    FORT_PACKET_IO io; /* must be first! */

    struct fort_pending_packet *next;

    UCHAR inbound : 1;
    UCHAR app_asked : 1; /* asked by the App's data, else by a Rule: decided by the user only */
    UCHAR unlogged : 1; /* not shown to the user: blocked by the worker */
    UCHAR publisher_pended : 1; /* pended silently till the process's file is checked */
    UCHAR inherited : 1; /* the App's name is inherited: its snapshot isn't the process's file */

    /* The inbound connection's CONN kept after the packet: it's blocked without its
     * reauthorization */
    UINT16 conn_log_len;

    UINT32 process_id; /* to reauthorize the connections of the process allowed by the user */

    UINT64 flow_id; /* the connection's id to decide it by the user or the timeout */

    UINT64 endpoint_handle; /* the proxied UDP socket's: its reauthorization has none */

    HANDLE completion_context;

    PFORT_PSNAME_NODE ps_name; /* the App's referenced path for its limits */

    FORT_FLOW_ORIGIN origin; /* the System's connection's sender, the proxied one's remote */
} FORT_PENDING_PACKET, *PFORT_PENDING_PACKET;

typedef const FORT_PENDING_PACKET *PCFORT_PENDING_PACKET;

#define FORT_PENDING_PACKET_COUNT_MAX 1024

/* An App's limits: the inbound connection is decided by the filters only, one is enough to show */
#define FORT_PENDING_APP_INBOUND_COUNT_MAX  1
#define FORT_PENDING_APP_OUTBOUND_COUNT_MAX 9

#define FORT_PENDING_FLOW_COUNT_MAX 0xFFFF /* the flows' lists by the 16-bit count */

/* The decided connection's reauthorization follows its completion in milliseconds: the not taken
 * one (e.g. closed meanwhile) expires after the seconds, dropped by the next decision */
#define FORT_PENDING_DECIDED_FLOW_SECONDS 10

/* The completed connection decided by the user or the timeout, or sent by a process */
typedef struct fort_pending_decided_flow
{
    UINT64 flow_id; /* must be first: the binary search by it */

    /* The decision for its first reauthorization: FORT_CONN_REASON_ASK_ALLOWED (allowed once by
     * the user), FORT_CONN_REASON_ASK_BLOCKED, FORT_CONN_REASON_ASK_TIMEOUT or
     * FORT_CONN_REASON_PUBLISHER_PENDING (its process's file is checked), else 0 */
    UCHAR reason;

    UINT64 endpoint_handle; /* the proxied UDP socket's: for the connection's reauthorizations */

    FORT_FLOW_ORIGIN origin; /* for the connection's reauthorizations till the expiration */

    INT64 expire_time; /* the interrupt time */
} FORT_PENDING_DECIDED_FLOW, *PFORT_PENDING_DECIDED_FLOW;

typedef const FORT_PENDING_DECIDED_FLOW *PCFORT_PENDING_DECIDED_FLOW;

typedef struct fort_pending
{
    HANDLE injection_transport4_in_id;
    HANDLE injection_transport4_out_id;
    HANDLE injection_transport6_in_id;
    HANDLE injection_transport6_out_id;

    LONG volatile inject_count; /* asynchronous injections in progress */

    UINT16 packet_count;

    UINT16 volatile decided_flow_count; /* checked without the lock: usually empty */

    /* The reauthorized connections to be found by their reauthorization: sorted */
    PFORT_PENDING_DECIDED_FLOW decided_flows;

    PFORT_PENDING_PACKET packets_head;

    KSPIN_LOCK lock;
} FORT_PENDING, *PFORT_PENDING;

typedef const FORT_PENDING *PCFORT_PENDING;

/* The reauthorized connections look up the decided flows' origins only while they are kept */
inline static BOOL fort_pending_has_decided_flows(PCFORT_PENDING pending)
{
    return pending->decided_flow_count != 0;
}

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_pending_packet_conn_set(PFORT_PENDING_PACKET pkt, PCFORT_CONF_META_CONN conn);

FORT_API void fort_pending_packet_free(PFORT_PENDING_PACKET pkt);

FORT_API void fort_pending_open(PFORT_PENDING pending);

FORT_API void fort_pending_close(PFORT_PENDING pending);

FORT_API void fort_pending_clear(PFORT_PENDING pending);

/* The flow ids are sorted by the master */
FORT_API NTSTATUS fort_pending_block_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count);

/* The flow ids are sorted by the master */
FORT_API NTSTATUS fort_pending_reauth_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count);

FORT_API NTSTATUS fort_pending_complete_proc(PFORT_PENDING pending, UINT32 process_id);

/* The exited process's file isn't checked: block its connections pended silently for the check */
FORT_API void fort_pending_block_proc_file(PFORT_PENDING pending, UINT32 process_id);

/* The flow ids are sorted by the master */
FORT_API NTSTATUS fort_pending_allow_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count);

/* The flow ids are sorted by the master */
FORT_API NTSTATUS fort_pending_timeout_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count);

/* The decided connection's reason, else 0. Its first reauthorization takes it: then the allowed
 * one's associated flow keeps it */
FORT_API UCHAR fort_pending_flow_reason(PFORT_PENDING pending, UINT64 flow_id, BOOL take);

/* The reauthorized connection's kept origin: its flow has no context yet; FALSE when it has none */
FORT_API BOOL fort_pending_flow_origin(
        PFORT_PENDING pending, UINT64 flow_id, PFORT_FLOW_ORIGIN origin, PUINT64 endpoint_handle);

FORT_API BOOL fort_pending_conn_pended(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn);

FORT_API void fort_pending_reauth(PFORT_PENDING pending);

/* Reauthorizes the connections pended till the processes' files are checked and the asked ones
 * decided by them */
FORT_API NTSTATUS fort_pending_complete_procs_file(
        PFORT_PENDING pending, PCFORT_PROC_PUBLISHER procs, UINT32 count);

FORT_API BOOL fort_pending_conn_unlogged(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn);

FORT_API void fort_pending_block_unlogged(PFORT_PENDING pending);

/* STATUS_ALREADY_REGISTERED: the connection's repeated packet or the App's one over its limit */
FORT_API NTSTATUS fort_pending_add_packet(
        PFORT_PENDING pending, PCFORT_CALLOUT_ARG ca, PCFORT_CALLOUT_ALE_EXTRA cx, BOOL log_conn);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTPKT_PENDING_H
