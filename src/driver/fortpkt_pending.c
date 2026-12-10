/* Fort Firewall Pending Packets */

#include "fortpkt_pending.h"

#include "common/fortconf_conn.h"
#include "common/fortdef.h"

#include "fortcnf_conf.h"
#include "fortdev.h"
#include "fortps_file.h"
#include "fortthr.h"
#include "fortutl.h"

typedef BOOL fort_pending_packet_done_func(void *ctx, PCFORT_PENDING_PACKET pkt);

typedef struct fort_pending_walk
{
    UCHAR reauth : 1; /* reauthorize the done packets' connections, else block them */
    UCHAR log_decided : 1; /* log the done packets as decided by the driver itself */

    /* The decision kept for their reauthorization: FORT_CONN_REASON_ASK_ALLOWED (allow once),
     * FORT_CONN_REASON_ASK_BLOCKED, FORT_CONN_REASON_ASK_TIMEOUT or
     * FORT_CONN_REASON_PUBLISHER_PENDING, else 0 */
    UCHAR reason;

    fort_pending_packet_done_func *done_func;
    void *ctx; /* the done_func's context */

    PFORT_PENDING_PACKET packets; /* the done packets */
} FORT_PENDING_WALK, *PFORT_PENDING_WALK;

typedef const FORT_PENDING_WALK *PCFORT_PENDING_WALK;

typedef struct fort_pending_procs_ctx
{
    UINT32 count;

    PCFORT_PROC_PUBLISHER procs;
} FORT_PENDING_PROCS_CTX, *PFORT_PENDING_PROCS_CTX;

typedef const FORT_PENDING_PROCS_CTX *PCFORT_PENDING_PROCS_CTX;

typedef struct fort_pending_reauth_ctx
{
    FORT_CONF_FLAGS conf_flags;

    PFORT_CONF_REF conf_ref;

    PCFORT_PENDING_PROCS_CTX procs; /* of the processes' file checks */
} FORT_PENDING_REAUTH_CTX, *PFORT_PENDING_REAUTH_CTX;

typedef const FORT_PENDING_REAUTH_CTX *PCFORT_PENDING_REAUTH_CTX;

typedef struct fort_pending_app_state
{
    UINT16 inbound_count : 8;
    UINT16 outbound_count : 7;
    UINT16 flow_pended : 1; /* the connection's repeated packet */
} FORT_PENDING_APP_STATE, *PFORT_PENDING_APP_STATE;

typedef struct fort_pending_flows_ctx
{
    UINT16 count;

    const UINT64 *flow_ids;
} FORT_PENDING_FLOWS_CTX, *PFORT_PENDING_FLOWS_CTX;

typedef const FORT_PENDING_FLOWS_CTX *PCFORT_PENDING_FLOWS_CTX;

typedef struct fort_pending_decided_ctx
{
    UINT16 count;
    UINT16 size; /* the decided flows' new array's size */

    INT64 now; /* the interrupt time of the decision */

    PFORT_PENDING_DECIDED_FLOW flows; /* the new array */
} FORT_PENDING_DECIDED_CTX, *PFORT_PENDING_DECIDED_CTX;

inline static char *fort_pending_packet_conn_log(PFORT_PENDING_PACKET pkt)
{
    return (char *) (pkt + 1);
}

FORT_API void fort_pending_packet_conn_set(PFORT_PENDING_PACKET pkt, PCFORT_CONF_META_CONN conn)
{
    pkt->app_asked = (UCHAR) conn->app_asked;
    pkt->inbound = (UCHAR) conn->inbound;
    pkt->publisher_pended = (UCHAR) (conn->file_unknown && !conn->ask_to_connect);
    pkt->inherited = (UCHAR) conn->inherited;
    pkt->process_id = conn->process_id;
    pkt->flow_id = conn->flow_id;

    fort_flow_conn_origin(conn, &pkt->origin);
}

static PFORT_PENDING_PACKET fort_pending_packet_new(PCFORT_CONF_META_CONN conn, BOOL log_conn)
{
    /* The process's name, if any, is found by the connection's path */
    PFORT_PSNAME_NODE ps_name = fort_psname_get(&fort_device()->ps_names, &conn->path);
    if (ps_name == NULL)
        return NULL;

    FORT_BUFFER_CONN_LOG conn_log = { 0 };
    if (log_conn) {
        conn_log = fort_buffer_conn_keep_log(conn);
    }

    PFORT_PENDING_PACKET pkt =
            fort_mem_alloc(sizeof(FORT_PENDING_PACKET) + conn_log.len, FORT_PACKET_POOL_TAG);
    if (pkt == NULL) {
        fort_psname_put(&fort_device()->ps_names, ps_name);
        return NULL;
    }

    RtlZeroMemory(pkt, sizeof(FORT_PENDING_PACKET));

    pkt->conn_log_len = (UINT16) conn_log.len;
    pkt->ps_name = ps_name;

    if (conn_log.len != 0) {
        fort_buffer_conn_keep(fort_pending_packet_conn_log(pkt), conn, &conn_log);
    }

    return pkt;
}

inline static void fort_pending_packet_del(PFORT_PENDING_PACKET pkt)
{
    fort_mem_free(pkt, FORT_PACKET_POOL_TAG);
}

FORT_API void fort_pending_packet_free(PFORT_PENDING_PACKET pkt)
{
    fort_packet_free(&pkt->io);

    fort_psname_put(&fort_device()->ps_names, pkt->ps_name);

    fort_pending_packet_del(pkt);
}

static void fort_pending_app_state_add(
        PFORT_PENDING_APP_STATE state, PCFORT_PENDING_PACKET pkt, UINT64 flow_id)
{
    state->flow_pended |= (pkt->flow_id == flow_id);

    /* The silent ones wait for the file's check, not for the user: they aren't limited per App */
    if (pkt->publisher_pended)
        return;

    if (pkt->inbound) {
        state->inbound_count++;
    } else {
        state->outbound_count++;
    }
}

/* The App's packet: by its interned name, else by its path */
inline static BOOL fort_pending_packet_app(
        PCFORT_PENDING_PACKET pkt, PCFORT_CONF_META_CONN conn, PFORT_PSNAME_NODE ps_name)
{
    /* The equal interned names are the same one */
    if (ps_name != NULL) {
        return pkt->ps_name == ps_name;
    }

    return fort_psname_equal(pkt->ps_name, &conn->path);
}

static FORT_PENDING_APP_STATE fort_pending_app_state_locked(
        PFORT_PENDING pending, PCFORT_CONF_META_CONN conn, PFORT_PSNAME_NODE ps_name)
{
    FORT_PENDING_APP_STATE state = { 0 };

    PCFORT_PENDING_PACKET pkt = pending->packets_head;

    for (; pkt != NULL; pkt = pkt->next) {
        if (fort_pending_packet_app(pkt, conn, ps_name)) {
            fort_pending_app_state_add(&state, pkt, conn->flow_id);
        }
    }

    return state;
}

static BOOL fort_pending_conn_pended_locked(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn,
        PFORT_PSNAME_NODE ps_name, BOOL app_limited)
{
    const FORT_PENDING_APP_STATE state = fort_pending_app_state_locked(pending, conn, ps_name);

    if (state.flow_pended)
        return TRUE;

    if (!app_limited)
        return FALSE;

    /* Check the App's Limits */
    return conn->inbound ? state.inbound_count >= FORT_PENDING_APP_INBOUND_COUNT_MAX
                         : state.outbound_count >= FORT_PENDING_APP_OUTBOUND_COUNT_MAX;
}

/* Binary search of the items sorted by their first field, the flow's id: the flow's index or the
 * count, when not found */
static UINT32 fort_pending_flow_index(
        const void *items, UINT32 count, UINT32 item_size, UINT64 flow_id)
{
    UINT32 low = 0;
    UINT32 high = count;

    while (low < high) {
        const UINT32 mid = low + (high - low) / 2;
        const UINT64 id = *(const UINT64 *) ((const char *) items + mid * item_size);

        if (id == flow_id)
            return mid;

        if (id < flow_id) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }

    return count;
}

/* Sorted insertion into the array with the room for it */
static UINT16 fort_pending_decided_flow_insert(
        PFORT_PENDING_DECIDED_FLOW flows, UINT16 count, const FORT_PENDING_DECIDED_FLOW flow)
{
    UINT16 i = count;

    while (i > 0 && flows[i - 1].flow_id > flow.flow_id) {
        flows[i] = flows[i - 1];
        --i;
    }

    flows[i] = flow;

    return count + 1;
}

/* Copy the not expired ones */
static UINT16 fort_pending_decided_flows_copy(PFORT_PENDING_DECIDED_FLOW flows,
        PCFORT_PENDING_DECIDED_FLOW old_flows, UINT16 old_count, INT64 now)
{
    UINT16 count = 0;

    for (UINT16 i = 0; i < old_count; ++i) {
        if (old_flows[i].expire_time > now) {
            flows[count++] = old_flows[i];
        }
    }

    return count;
}

inline static UINT32 fort_pending_decided_flow_index_locked(PFORT_PENDING pending, UINT64 flow_id)
{
    return fort_pending_flow_index(pending->decided_flows, pending->decided_flow_count,
            sizeof(FORT_PENDING_DECIDED_FLOW), flow_id);
}

/* The not expired decided flow, else NULL */
static PFORT_PENDING_DECIDED_FLOW fort_pending_decided_flow_get_locked(
        PFORT_PENDING pending, UINT64 flow_id, UINT32 *index)
{
    *index = fort_pending_decided_flow_index_locked(pending, flow_id);
    if (*index >= pending->decided_flow_count)
        return NULL;

    PFORT_PENDING_DECIDED_FLOW flow = &pending->decided_flows[*index];

    return (flow->expire_time > (INT64) KeQueryInterruptTime()) ? flow : NULL;
}

static void fort_pending_decided_flow_remove_locked(PFORT_PENDING pending, UINT32 index)
{
    PFORT_PENDING_DECIDED_FLOW flows = pending->decided_flows;
    const UINT32 count = pending->decided_flow_count;

    RtlMoveMemory(flows + index, flows + index + 1,
            (count - index - 1) * sizeof(FORT_PENDING_DECIDED_FLOW));

    pending->decided_flow_count = (UINT16) (count - 1);
}

static BOOL fort_pending_procs_listed(PCFORT_PENDING_PROCS_CTX pc, UINT32 process_id)
{
    for (UINT32 i = 0; i < pc->count; ++i) {
        if (pc->procs[i].process_id == process_id)
            return TRUE;
    }

    return FALSE;
}

static BOOL fort_pending_packet_file_checked(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    PCFORT_PENDING_PROCS_CTX pc = ctx;

    return pkt->publisher_pended && fort_pending_procs_listed(pc, pkt->process_id);
}

static NTSTATUS fort_pending_check_proc_file(PCFORT_CONF_META_CONN conn, PCFORT_PENDING_PACKET pkt)
{
    if (!conn->file_unknown)
        return STATUS_SUCCESS;

    PFORT_PSTREE ps_tree = &fort_device()->ps_tree;

    /* The process's file is checked meanwhile: its checking reauthorizes only the pended ones */
    if (fort_pstree_proc_file_checked(
                ps_tree, conn->process_id, conn->app.data.app_id, /*app_file=*/NULL))
        return STATUS_RETRY;

    /* The exited process's file isn't checked and its exit has blocked the pended ones: drop, the
     * asked one waits for the user */
    if (fort_pstree_proc_closed(ps_tree, conn->process_id)) {
        return pkt->publisher_pended ? STATUS_ALREADY_REGISTERED : STATUS_SUCCESS;
    }

    /* Nothing would end the wait: the requested check has failed or was for another Program */
    if (!fort_pstree_proc_file_requested(ps_tree, conn->process_id))
        return STATUS_REQUEST_ABORTED;

    return STATUS_SUCCESS;
}

static NTSTATUS fort_pending_add_packet_locked(PFORT_PENDING pending, PCFORT_CALLOUT_ARG ca,
        PCFORT_CONF_META_CONN conn, PFORT_PENDING_PACKET pkt)
{
    NTSTATUS status;

    /* The closing device clears the flag before the pending packets: the one added later isn't
     * decided by the next master */
    if (!fort_device_opened())
        return STATUS_DEVICE_NOT_CONNECTED;

    status = fort_pending_check_proc_file(conn, pkt);
    if (!NT_SUCCESS(status))
        return status;

    /* Check the Limits */
    if (pending->packet_count >= FORT_PENDING_PACKET_COUNT_MAX)
        return STATUS_INSUFFICIENT_RESOURCES;

    if (fort_pending_conn_pended_locked(
                pending, conn, pkt->ps_name, /*app_limited=*/!pkt->publisher_pended))
        return STATUS_ALREADY_REGISTERED;

    status = FwpsPendOperation0(ca->inMetaValues->completionHandle, &pkt->completion_context);
    if (!NT_SUCCESS(status))
        return status;

    pending->packet_count++;

    pkt->next = pending->packets_head;
    pending->packets_head = pkt;

    /* The closed decided flow's id may be reused by the new flow */
    const UINT32 index = fort_pending_decided_flow_index_locked(pending, pkt->flow_id);
    if (index < pending->decided_flow_count) {
        fort_pending_decided_flow_remove_locked(pending, index);
    }

    return STATUS_SUCCESS;
}

static NTSTATUS fort_pending_add_packet_list(PFORT_PENDING pending, PCFORT_CALLOUT_ARG ca,
        PCFORT_CONF_META_CONN conn, PFORT_PENDING_PACKET pkt)
{
    NTSTATUS status;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    status = fort_pending_add_packet_locked(pending, ca, conn, pkt);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return status;
}

static void fort_pending_walk_locked(PFORT_PENDING pending, PFORT_PENDING_WALK walk)
{
    PFORT_PENDING_PACKET *pkt_link = &pending->packets_head;

    while (*pkt_link != NULL) {
        PFORT_PENDING_PACKET pkt = *pkt_link;

        if (!walk->done_func(walk->ctx, pkt)) {
            pkt_link = &pkt->next;
            continue;
        }

        /* Move the done packet */
        *pkt_link = pkt->next;
        pending->packet_count--;

        pkt->next = walk->packets;
        walk->packets = pkt;
    }
}

static void fort_pending_walk(PFORT_PENDING pending, PFORT_PENDING_WALK walk)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    fort_pending_walk_locked(pending, walk);

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

static BOOL fort_pending_packet_inject(PCFORT_PENDING_WALK walk, PFORT_PENDING_PACKET pkt)
{
    if (pkt->io.netBufList == NULL)
        return FALSE; /* not cloned */

    if (walk->reason == FORT_CONN_REASON_PUBLISHER_PENDING) {
        pkt->io.flags |= FORT_PACKET_FILE_CHECKED;
    }

    return NT_SUCCESS(fort_packet_inject(&pkt->io));
}

/* The blocked inbound connection isn't reauthorized: log its kept CONN with the decision */
static void fort_pending_packet_log_conn(PCFORT_PENDING_WALK walk, PFORT_PENDING_PACKET pkt)
{
    if (walk->reauth || walk->reason == FORT_CONN_REASON_UNKNOWN)
        return;

    if (pkt->conn_log_len == 0)
        return;

    fort_buffer_conn_kept_write(&fort_device()->buffer, fort_pending_packet_conn_log(pkt),
            pkt->conn_log_len, walk->reason);
}

/* The service's pending connection is decided without it */
static void fort_pending_packet_log_decided(PCFORT_PENDING_WALK walk, PCFORT_PENDING_PACKET pkt)
{
    if (!walk->log_decided)
        return;

    fort_buffer_pending_decided_write(&fort_device()->buffer, pkt->flow_id);
}

static void fort_pending_packets_complete(PCFORT_PENDING_WALK walk)
{
    PFORT_PENDING_PACKET pkt = walk->packets;

    while (pkt != NULL) {
        PFORT_PENDING_PACKET next = pkt->next;

        /* Reauthorize the connection */
        FwpsCompleteOperation0(pkt->completion_context, NULL);

        fort_pending_packet_log_decided(walk, pkt);

        /* Re-inject the cloned packet, it's checked again */
        if (!(walk->reauth && fort_pending_packet_inject(walk, pkt))) {
            fort_pending_packet_log_conn(walk, pkt);
            fort_pending_packet_free(pkt);
        }

        pkt = next;
    }
}

/* The decided connections and the ones sent by a process are found by their reauthorization */
inline static BOOL fort_pending_packet_decided_kept(
        PCFORT_PENDING_WALK walk, PCFORT_PENDING_PACKET pkt)
{
    return walk->reason != FORT_CONN_REASON_UNKNOWN || fort_flow_origin_kept(&pkt->origin);
}

static UINT32 fort_pending_decided_kept_count(PCFORT_PENDING_WALK walk)
{
    UINT32 count = 0;

    PCFORT_PENDING_PACKET pkt = walk->packets;

    for (; pkt != NULL; pkt = pkt->next) {
        if (fort_pending_packet_decided_kept(walk, pkt)) {
            ++count;
        }
    }

    return count;
}

static void fort_pending_decided_flows_add(PFORT_PENDING_DECIDED_CTX dc, PCFORT_PENDING_WALK walk)
{
    const INT64 expire_time = dc->now + (INT64) FORT_PENDING_DECIDED_FLOW_SECONDS * 10000000;

    PCFORT_PENDING_PACKET pkt = walk->packets;

    for (; pkt != NULL; pkt = pkt->next) {
        if (!fort_pending_packet_decided_kept(walk, pkt))
            continue;

        const FORT_PENDING_DECIDED_FLOW flow = {
            .flow_id = pkt->flow_id,
            .reason = walk->reason,
            .endpoint_handle = pkt->endpoint_handle,
            .origin = pkt->origin,
            .expire_time = expire_time,
        };

        dc->count = fort_pending_decided_flow_insert(dc->flows, dc->count, flow);
    }
}

/* Returns the array to free: the old decided flows' one, else the new one without the room */
static PFORT_PENDING_DECIDED_FLOW fort_pending_decided_flows_merge_locked(PFORT_PENDING pending,
        PCFORT_PENDING_WALK walk, PFORT_PENDING_DECIDED_CTX dc, UINT32 added_count)
{
    PFORT_PENDING_DECIDED_FLOW old_flows = pending->decided_flows;
    const UINT16 old_count = pending->decided_flow_count;

    /* The decided flows are added meanwhile */
    if (old_count + added_count > dc->size) {
        return dc->flows;
    }

    /* The not taken ones are dropped by their expiration */
    dc->count = fort_pending_decided_flows_copy(dc->flows, old_flows, old_count, dc->now);

    fort_pending_decided_flows_add(dc, walk);

    pending->decided_flows = dc->flows;
    pending->decided_flow_count = dc->count;

    return old_flows;
}

/* Returns the new array's use: else it's freed without the room */
static BOOL fort_pending_decided_flows_merge(PFORT_PENDING pending, PCFORT_PENDING_WALK walk,
        PFORT_PENDING_DECIDED_CTX dc, UINT32 added_count)
{
    PFORT_PENDING_DECIDED_FLOW free_flows;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);
    {
        free_flows = fort_pending_decided_flows_merge_locked(pending, walk, dc, added_count);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    if (free_flows != NULL) {
        fort_mem_free(free_flows, FORT_PACKET_POOL_TAG);
    }

    return free_flows != dc->flows;
}

static NTSTATUS fort_pending_decided_flows_add_walk(PFORT_PENDING pending, PCFORT_PENDING_WALK walk)
{
    const UINT32 added_count = fort_pending_decided_kept_count(walk);
    if (added_count == 0)
        return STATUS_SUCCESS;

    for (;;) {
        /* The room for the decided flows and the done packets' ones */
        const UINT32 size = pending->decided_flow_count + added_count;
        if (size > FORT_PENDING_FLOW_COUNT_MAX)
            return STATUS_INSUFFICIENT_RESOURCES;

        FORT_PENDING_DECIDED_CTX dc = {
            .size = (UINT16) size,
            .now = (INT64) KeQueryInterruptTime(),
            .flows = fort_mem_alloc(size * sizeof(FORT_PENDING_DECIDED_FLOW), FORT_PACKET_POOL_TAG),
        };

        if (dc.flows == NULL)
            return STATUS_INSUFFICIENT_RESOURCES;

        if (fort_pending_decided_flows_merge(pending, walk, &dc, added_count))
            return STATUS_SUCCESS;
    }
}

static NTSTATUS fort_pending_complete_walk(PFORT_PENDING pending, PFORT_PENDING_WALK walk)
{
    fort_pending_walk(pending, walk);

    /* Without the memory they're completed without their kept decision */
    const NTSTATUS status = fort_pending_decided_flows_add_walk(pending, walk);

    /* Re-inject the reauthorized ones' packets, block the others (e.g. timed out) */
    fort_pending_packets_complete(walk);

    return status;
}

FORT_API void fort_pending_open(PFORT_PENDING pending)
{
    FwpsInjectionHandleCreate0(
            AF_INET, FWPS_INJECTION_TYPE_TRANSPORT, &pending->injection_transport4_in_id);
    FwpsInjectionHandleCreate0(
            AF_INET, FWPS_INJECTION_TYPE_TRANSPORT, &pending->injection_transport4_out_id);
    FwpsInjectionHandleCreate0(
            AF_INET6, FWPS_INJECTION_TYPE_TRANSPORT, &pending->injection_transport6_in_id);
    FwpsInjectionHandleCreate0(
            AF_INET6, FWPS_INJECTION_TYPE_TRANSPORT, &pending->injection_transport6_out_id);

    KeInitializeSpinLock(&pending->lock);
}

static void fort_pending_wait_injections(PFORT_PENDING pending)
{
    for (;;) {
        const LONG inject_count = InterlockedOr(&pending->inject_count, 0);

        fort_thread_delay(/*msecs=*/10);

        if (inject_count == 0)
            break; /* Check the extra one time to ensure the completion's exit */
    }
}

FORT_API void fort_pending_close(PFORT_PENDING pending)
{
    /* Complete the pending connections */
    fort_pending_clear(pending);

    /* Wait for the asynchronous injections before their handles' destruction */
    fort_pending_wait_injections(pending);

    FwpsInjectionHandleDestroy0(pending->injection_transport4_in_id);
    FwpsInjectionHandleDestroy0(pending->injection_transport4_out_id);
    FwpsInjectionHandleDestroy0(pending->injection_transport6_in_id);
    FwpsInjectionHandleDestroy0(pending->injection_transport6_out_id);
}

static BOOL fort_pending_packet_any(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    UNUSED(ctx);
    UNUSED(pkt);

    return TRUE;
}

static void fort_pending_decided_flows_clear(PFORT_PENDING pending)
{
    PFORT_PENDING_DECIDED_FLOW flows;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    flows = pending->decided_flows;

    pending->decided_flows = NULL;
    pending->decided_flow_count = 0;

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    if (flows != NULL) {
        fort_mem_free(flows, FORT_PACKET_POOL_TAG);
    }
}

FORT_API void fort_pending_clear(PFORT_PENDING pending)
{
    FORT_PENDING_WALK walk = {
        .done_func = &fort_pending_packet_any,
    };

    /* Complete the connections without re-injecting their packets */
    fort_pending_complete_walk(pending, &walk);

    /* The closed master's decided connections */
    fort_pending_decided_flows_clear(pending);
}

static BOOL fort_pending_packet_listed(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    PCFORT_PENDING_FLOWS_CTX fc = ctx;

    return fort_pending_flow_index(fc->flow_ids, fc->count, sizeof(UINT64), pkt->flow_id)
            < fc->count;
}

static NTSTATUS fort_pending_complete_listed(
        PFORT_PENDING pending, FORT_PENDING_WALK walk, const UINT64 *flow_ids, UINT16 count)
{
    FORT_PENDING_FLOWS_CTX fc = {
        .count = count,
        .flow_ids = flow_ids,
    };

    walk.done_func = &fort_pending_packet_listed;
    walk.ctx = &fc;

    return fort_pending_complete_walk(pending, &walk);
}

FORT_API NTSTATUS fort_pending_block_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count)
{
    const FORT_PENDING_WALK walk = {
        .reason = FORT_CONN_REASON_ASK_BLOCKED,
    };

    return fort_pending_complete_listed(pending, walk, flow_ids, count);
}

FORT_API NTSTATUS fort_pending_reauth_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count)
{
    const FORT_PENDING_WALK walk = {
        .reauth = TRUE,
    };

    return fort_pending_complete_listed(pending, walk, flow_ids, count);
}

static BOOL fort_pending_packet_proc(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    const UINT32 *process_id = ctx;

    return pkt->process_id == *process_id;
}

FORT_API NTSTATUS fort_pending_complete_proc(PFORT_PENDING pending, UINT32 process_id)
{
    FORT_PENDING_WALK walk = {
        .reauth = TRUE,
        .done_func = &fort_pending_packet_proc,
        .ctx = &process_id,
    };

    return fort_pending_complete_walk(pending, &walk);
}

static BOOL fort_pending_packet_proc_file(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    return pkt->publisher_pended && fort_pending_packet_proc(ctx, pkt);
}

FORT_API void fort_pending_block_proc_file(PFORT_PENDING pending, UINT32 process_id)
{
    FORT_PENDING_WALK walk = {
        .done_func = &fort_pending_packet_proc_file,
        .ctx = &process_id,
    };

    fort_pending_complete_walk(pending, &walk);
}

FORT_API NTSTATUS fort_pending_allow_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count)
{
    const FORT_PENDING_WALK walk = {
        .reauth = TRUE,
        .reason = FORT_CONN_REASON_ASK_ALLOWED,
    };

    return fort_pending_complete_listed(pending, walk, flow_ids, count);
}

FORT_API NTSTATUS fort_pending_timeout_flows(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count)
{
    const FORT_PENDING_WALK walk = {
        .reason = FORT_CONN_REASON_ASK_TIMEOUT,
    };

    return fort_pending_complete_listed(pending, walk, flow_ids, count);
}

static UCHAR fort_pending_flow_reason_locked(PFORT_PENDING pending, UINT64 flow_id, BOOL take)
{
    UINT32 index;
    PFORT_PENDING_DECIDED_FLOW flow =
            fort_pending_decided_flow_get_locked(pending, flow_id, &index);

    if (flow == NULL)
        return FORT_CONN_REASON_UNKNOWN;

    const UCHAR reason = flow->reason;

    if (!take)
        return reason;

    /* The connection's next reauthorizations find its origin till the expiration */
    if (fort_flow_origin_kept(&flow->origin)) {
        flow->reason = FORT_CONN_REASON_UNKNOWN;
    } else {
        fort_pending_decided_flow_remove_locked(pending, index);
    }

    return reason;
}

FORT_API UCHAR fort_pending_flow_reason(PFORT_PENDING pending, UINT64 flow_id, BOOL take)
{
    if (!fort_pending_has_decided_flows(pending))
        return FORT_CONN_REASON_UNKNOWN;

    UCHAR reason;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    reason = fort_pending_flow_reason_locked(pending, flow_id, take);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return reason;
}

FORT_API BOOL fort_pending_flow_origin(
        PFORT_PENDING pending, UINT64 flow_id, PFORT_FLOW_ORIGIN origin, PUINT64 endpoint_handle)
{
    if (!fort_pending_has_decided_flows(pending))
        return FALSE;

    BOOL kept = FALSE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);
    {
        UINT32 index;
        PCFORT_PENDING_DECIDED_FLOW flow =
                fort_pending_decided_flow_get_locked(pending, flow_id, &index);

        if (flow != NULL) {
            *origin = flow->origin;
            *endpoint_handle = flow->endpoint_handle;
            kept = fort_flow_origin_kept(origin);
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return kept;
}

FORT_API BOOL fort_pending_conn_pended(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn)
{
    BOOL pended;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    /* The App's name isn't interned yet */
    pended = fort_pending_conn_pended_locked(pending, conn, /*ps_name=*/NULL, /*app_limited=*/TRUE);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return pended;
}

/* Finds the Program by the path, then by the process's file, if it's needed: FALSE, when the file
 * isn't checked yet. The file's last check for any Program decides, as it decides the
 * reauthorization: a Program added for the asked connection doesn't wait for its own check */
static BOOL fort_pending_packet_app_find(
        PFORT_CONF_REF conf_ref, PCFORT_PENDING_PACKET pkt, PFORT_CONF_APP_FIND_RESULT app)
{
    PCFORT_CONF conf = &conf_ref->conf;

    const FORT_APP_PATH path = fort_psname_path(pkt->ps_name);

    *app = fort_conf_app_find(conf, &path, fort_conf_exe_find, conf_ref);

    if (!fort_conf_app_file_needed(conf, &app->data, pkt->inherited))
        return TRUE;

    FORT_APP_FILE file = { 0 };

    if (!fort_pstree_proc_file_answered(&fort_device()->ps_tree, pkt->process_id, &file))
        return FALSE;

    *app = fort_conf_app_file_find(conf, &path, *app, file);

    return TRUE;
}

static BOOL fort_pending_packet_decided(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    PCFORT_PENDING_REAUTH_CTX rc = ctx;

    PFORT_CONF_REF conf_ref = rc->conf_ref;

    /* The closed device blocks them by the clearing */
    if (conf_ref == NULL)
        return FALSE;

    if (!rc->conf_flags.filter_enabled)
        return TRUE;

    /* The Rule's decision can't be checked without the connection */
    if (!pkt->app_asked)
        return FALSE;

    FORT_CONF_APP_FIND_RESULT app;
    if (!fort_pending_packet_app_find(conf_ref, pkt, &app))
        return FALSE;

    return !(fort_conf_app_asked(rc->conf_flags, app.data) || app.data.flags.ask);
}

static BOOL fort_pending_packet_procs_decided(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    PCFORT_PENDING_REAUTH_CTX rc = ctx;

    return fort_pending_procs_listed(rc->procs, pkt->process_id)
            && fort_pending_packet_decided(ctx, pkt);
}

/* Reauthorizes the decided connections */
static void fort_pending_reauth_walk(PFORT_PENDING pending,
        fort_pending_packet_done_func *done_func, PCFORT_PENDING_PROCS_CTX procs)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    FORT_PENDING_REAUTH_CTX rc = {
        .conf_flags = fort_device_conf_flags(device_conf),
        .conf_ref = fort_conf_ref_take(device_conf),
        .procs = procs,
    };

    FORT_PENDING_WALK walk = {
        .reauth = TRUE,
        .log_decided = TRUE,
        .done_func = done_func,
        .ctx = &rc,
    };

    fort_pending_complete_walk(pending, &walk);

    if (rc.conf_ref != NULL) {
        fort_conf_ref_put(device_conf, rc.conf_ref);
    }
}

FORT_API void fort_pending_reauth(PFORT_PENDING pending)
{
    fort_pending_reauth_walk(pending, &fort_pending_packet_decided, /*procs=*/NULL);
}

FORT_API NTSTATUS fort_pending_complete_procs_file(
        PFORT_PENDING pending, PCFORT_PROC_PUBLISHER procs, UINT32 count)
{
    FORT_PENDING_PROCS_CTX pc = {
        .count = count,
        .procs = procs,
    };

    FORT_PENDING_WALK walk = {
        .reauth = TRUE,
        .reason = FORT_CONN_REASON_PUBLISHER_PENDING,
        .done_func = &fort_pending_packet_file_checked,
        .ctx = &pc,
    };

    /* Reauthorize the processes' pended connections */
    const NTSTATUS status = fort_pending_complete_walk(pending, &walk);

    /* Reauthorize the asked ones decided by their processes' files */
    fort_pending_reauth_walk(pending, &fort_pending_packet_procs_decided, &pc);

    return status;
}

static PFORT_PENDING_PACKET fort_pending_flow_packet_locked(PFORT_PENDING pending, UINT64 flow_id)
{
    PFORT_PENDING_PACKET pkt = pending->packets_head;

    for (; pkt != NULL; pkt = pkt->next) {
        if (pkt->flow_id == flow_id)
            return pkt;
    }

    return NULL;
}

FORT_API BOOL fort_pending_conn_unlogged(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&pending->lock, &lock_queue);

    PFORT_PENDING_PACKET pkt = fort_pending_flow_packet_locked(pending, conn->flow_id);
    if (pkt != NULL) {
        pkt->unlogged = TRUE;
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return pkt != NULL;
}

static BOOL fort_pending_packet_unlogged(void *ctx, PCFORT_PENDING_PACKET pkt)
{
    UNUSED(ctx);

    return pkt->unlogged;
}

FORT_API void fort_pending_block_unlogged(PFORT_PENDING pending)
{
    FORT_PENDING_WALK walk = {
        .reason = FORT_CONN_REASON_ASK_BLOCKED,
        .done_func = &fort_pending_packet_unlogged,
    };

    fort_pending_complete_walk(pending, &walk);
}

FORT_API NTSTATUS fort_pending_add_packet(
        PFORT_PENDING pending, PCFORT_CALLOUT_ARG ca, PCFORT_CALLOUT_ALE_EXTRA cx, BOOL log_conn)
{
    NTSTATUS status;

    PCFORT_CONF_META_CONN conn = &cx->conn;

    if (!FWPS_IS_METADATA_FIELD_PRESENT(ca->inMetaValues, FWPS_METADATA_FIELD_COMPLETION_HANDLE))
        return STATUS_NOT_SUPPORTED;

    /* Create the Packet */
    PFORT_PENDING_PACKET pkt = fort_pending_packet_new(conn, log_conn);
    if (pkt == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    fort_pending_packet_conn_set(pkt, conn);

    pkt->endpoint_handle = cx->endpoint_handle;

    const UCHAR ipsec_flag = fort_packet_is_ipsec_protected(ca) ? FORT_PACKET_IPSEC_PROTECTED : 0;

    status = fort_packet_fill(ca, &pkt->io, ipsec_flag | FORT_PACKET_TYPE_PENDING);
    if (NT_SUCCESS(status)) {
        /* Add the Packet to the list */
        status = fort_pending_add_packet_list(pending, ca, conn, pkt);
    }

    if (!NT_SUCCESS(status)) {
        fort_pending_packet_free(pkt);
    }

    return status;
}
