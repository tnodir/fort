/* Fort Firewall Traffic Statistics */

#include "fortstat.h"

#include <assert.h>

#include "common/fortconf_proxy.h"
#include "common/fortdef.h"
#include "common/fortlog.h"

#include "fortutl.h"

#define FORT_STAT_POOL_TAG 'SwfF'

#define FORT_PROC_BAD_INDEX ((UINT16) - 1)
#define FORT_PROC_COUNT_MAX 0xFFFF

#define FORT_STAT_CLOSE_FLOWS_DELAY   50 /* msecs */
#define FORT_STAT_CLOSE_FLOWS_TIMEOUT 2000 /* msecs, when not waiting for all flows */

#define fort_stat_proc_hash(process_id) tommy_inthash_u32((UINT32) (process_id))
#define fort_flow_hash(flow_id)         tommy_inthash_u32((UINT32) (flow_id))

static void fort_stat_proc_active_add(PFORT_STAT stat, PFORT_STAT_PROC proc)
{
    if (proc->active)
        return;

    proc->active = TRUE;

    /* Add to active list */
    proc->next_active = stat->proc_active;
    stat->proc_active = proc;

    stat->proc_active_count++;
}

static int fort_stat_proc_cmp(const void *arg, const void *obj)
{
    const UINT32 *process_id = arg;
    const FORT_STAT_PROC *proc = obj;

    return proc->process_id != *process_id;
}

static PFORT_STAT_PROC fort_stat_proc_get(PFORT_STAT stat, UINT32 process_id, tommy_key_t pid_hash)
{
    return (PFORT_STAT_PROC) fort_tommy_hashdyn_find_node(
            &stat->procs_map, &fort_stat_proc_cmp, &process_id, pid_hash);
}

static void fort_stat_proc_free(PFORT_STAT stat, PFORT_STAT_PROC proc)
{
    tommy_hashdyn_remove_existing(&stat->procs_map, (tommy_hashdyn_node *) proc);

    /* Add to free list */
    proc->next = stat->proc_free;
    stat->proc_free = proc;
}

static PFORT_STAT_PROC fort_stat_proc_add(PFORT_STAT stat, UINT32 process_id)
{
    const tommy_key_t pid_hash = fort_stat_proc_hash(process_id);
    PFORT_STAT_PROC proc;

    if (stat->proc_free != NULL) {
        proc = stat->proc_free;
        stat->proc_free = proc->next;
    } else {
        const tommy_size_t size = tommy_arrayof_size(&stat->procs);

        if (size + 1 >= FORT_PROC_COUNT_MAX)
            return NULL;

        /* TODO: tommy_arrayof_insert_tail(): check calloc()'s result for NULL */
        proc = tommy_arrayof_insert_tail(&stat->procs);

        proc->proc_index = (UINT16) size;
    }

    tommy_hashdyn_insert(&stat->procs_map, (tommy_hashdyn_node *) proc, 0, pid_hash);

    proc->process_id = process_id;
    proc->traf.v = 0;
    proc->proc_stat = FALSE;
    proc->log_stat = TRUE;
    proc->active = FALSE;
    proc->named = FALSE;
    proc->proc_written = FALSE;
    proc->refcount = 0;

    return proc;
}

static void fort_stat_proc_unlog(PFORT_STAT_PROC proc)
{
    proc->proc_stat = FALSE;
}

static void fort_stat_proc_unlog_node(PVOID arg, PVOID proc_node)
{
    UNUSED(arg);

    fort_stat_proc_unlog(proc_node);
}

/* Is the process's PROC_NEW logged with the connection's ps name? */
inline static BOOL fort_stat_proc_log_taken(const FORT_STAT_PROC *proc, PCFORT_CONF_META_CONN conn)
{
    return proc->proc_stat && proc->named == (conn->ps_name != NULL);
}

static void fort_stat_proc_written_node(PVOID conn, PVOID proc_node)
{
    PFORT_STAT_PROC proc = proc_node;

    /* Not taken again by a connection of another ps name */
    if (fort_stat_proc_log_taken(proc, conn)) {
        proc->proc_written = TRUE;
    }
}

inline static void fort_stat_proc_inc(PFORT_STAT_PROC proc)
{
    ++proc->refcount;
}

inline static void fort_stat_proc_dec(PFORT_STAT stat, UINT16 proc_index)
{
    PFORT_STAT_PROC proc = tommy_arrayof_ref(&stat->procs, proc_index);

    if (--proc->refcount != 0 || proc->active)
        return;

    if (proc->proc_stat) {
        fort_stat_proc_active_add(stat, proc);
    } else {
        /* The process is terminated */
        fort_stat_proc_free(stat, proc);
    }
}

FORT_API UCHAR fort_stat_flags_set(PFORT_STAT stat, UCHAR flags, BOOL on)
{
    return on ? InterlockedOr8(&stat->flags, flags) : InterlockedAnd8(&stat->flags, ~flags);
}

FORT_API UCHAR fort_stat_flags(PFORT_STAT stat)
{
    return fort_stat_flags_set(stat, 0, TRUE);
}

inline static UINT32 fort_stat_callout_id(
        PFORT_STAT stat, enum FORT_STAT_CALLOUT_ID_TYPE calloutIdType)
{
    return stat->callout_ids[calloutIdType];
}

FORT_API UINT16 fort_flow_flags_set(PFORT_FLOW flow, UINT16 flags, BOOL on)
{
    SHORT volatile *flow_flags = (SHORT volatile *) &flow->opt.flags;

    return on ? InterlockedOr16(flow_flags, flags) : InterlockedAnd16(flow_flags, ~flags);
}

FORT_API UINT16 fort_flow_flags(PFORT_FLOW flow)
{
    return fort_flow_flags_set(flow, 0, TRUE);
}

static void fort_flow_active_add(PFORT_STAT stat, PFORT_FLOW flow)
{
    if ((flow->opt.flags & FORT_FLOW_TRAF_PENDING) != 0)
        return;

    fort_flow_flags_set(flow, FORT_FLOW_TRAF_PENDING, TRUE);

    /* Add to active list */
    flow->next_active = stat->flow_active;
    stat->flow_active = flow;

    stat->flow_active_count++;
}

static void fort_flow_conn_unlog_node(PVOID arg, PVOID flow_node)
{
    UNUSED(arg);

    fort_flow_flags_set(flow_node, FORT_FLOW_CONN_LOGGED, FALSE);
}

typedef struct fort_flow_context_transport_opt
{
    UINT16 in_layerId;
    UINT16 out_layerId;
    UINT32 in_calloutId;
    UINT32 out_calloutId;
} FORT_FLOW_CONTEXT_TRANSPORT_OPT, *PFORT_FLOW_CONTEXT_TRANSPORT_OPT;

static void fort_flow_context_transport_init(
        PFORT_STAT stat, BOOL isIPv6, PFORT_FLOW_CONTEXT_TRANSPORT_OPT opt)
{
    opt->in_layerId = isIPv6 ? FWPS_LAYER_INBOUND_TRANSPORT_V6 : FWPS_LAYER_INBOUND_TRANSPORT_V4;
    opt->out_layerId = isIPv6 ? FWPS_LAYER_OUTBOUND_TRANSPORT_V6 : FWPS_LAYER_OUTBOUND_TRANSPORT_V4;

    const enum FORT_STAT_CALLOUT_ID_TYPE in_calloutIdType =
            isIPv6 ? FORT_STAT_IN_TRANSPORT6_ID : FORT_STAT_IN_TRANSPORT4_ID;
    const enum FORT_STAT_CALLOUT_ID_TYPE out_calloutIdType =
            isIPv6 ? FORT_STAT_OUT_TRANSPORT6_ID : FORT_STAT_OUT_TRANSPORT4_ID;

    opt->in_calloutId = fort_stat_callout_id(stat, in_calloutIdType);
    opt->out_calloutId = fort_stat_callout_id(stat, out_calloutIdType);
}

inline static NTSTATUS fort_flow_context_transport_set(
        PFORT_STAT stat, UINT64 flow_id, UINT64 flowContext, BOOL isIPv6)
{
    FORT_FLOW_CONTEXT_TRANSPORT_OPT opt;

    fort_flow_context_transport_init(stat, isIPv6, &opt);

    NTSTATUS status;

    /* The outbound callout's flowDeleteFn doesn't lock the stat, so it's associated first */
    status = FwpsFlowAssociateContext0(flow_id, opt.out_layerId, opt.out_calloutId, flowContext);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    status = FwpsFlowAssociateContext0(flow_id, opt.in_layerId, opt.in_calloutId, flowContext);
    if (!NT_SUCCESS(status)) {
        FwpsFlowRemoveContext0(flow_id, opt.out_layerId, opt.out_calloutId);
        return status;
    }

    return STATUS_SUCCESS;
}

static NTSTATUS fort_flow_context_set(PFORT_STAT stat, PFORT_FLOW flow, BOOL isIPv6)
{
    const UINT64 flow_id = flow->flow_id;
    const UINT64 flowContext = (UINT64) flow;

    return fort_flow_context_transport_set(stat, flow_id, flowContext, isIPv6);
}

inline static BOOL fort_flow_context_removed(NTSTATUS status)
{
    return status == STATUS_SUCCESS || status == STATUS_PENDING;
}

static BOOL fort_flow_context_remove_id(PFORT_STAT stat, UINT64 flow_id, BOOL isIPv6)
{
    FORT_FLOW_CONTEXT_TRANSPORT_OPT opt;

    fort_flow_context_transport_init(stat, isIPv6, &opt);

    const NTSTATUS in_status = FwpsFlowRemoveContext0(flow_id, opt.in_layerId, opt.in_calloutId);
    const NTSTATUS out_status = FwpsFlowRemoveContext0(flow_id, opt.out_layerId, opt.out_calloutId);

    /* Both contexts must be removed, else the flow is aborted */
    return fort_flow_context_removed(in_status) && fort_flow_context_removed(out_status);
}

static void fort_flow_context_remove(PVOID stat_arg, PVOID flow_node)
{
    PFORT_STAT stat = stat_arg;
    PFORT_FLOW flow = flow_node;

    const UINT64 flow_id = flow->flow_id;

    const UINT16 flow_flags = fort_flow_flags(flow);
    const BOOL isIPv6 = (flow_flags & FORT_FLOW_IP6);

    /* Don't abort the flow on the next closing pass */
    if ((flow_flags & FORT_FLOW_CONTEXT_REMOVED) != 0)
        return;

    if (fort_flow_context_remove_id(stat, flow_id, isIPv6)) {
        fort_flow_flags_set(flow, FORT_FLOW_CONTEXT_REMOVED, TRUE);
        return;
    }

#if !defined(FORT_WIN7_COMPAT)
    /* The flow has associated context, but FwpsFlowRemoveContext0()
     * returns that there is no context as STATUS_UNSUCCESSFUL. */
    FwpsFlowAbort0(flow_id);
#endif
}

static int fort_flow_cmp(const void *arg, const void *obj)
{
    const UINT64 *flow_id = arg;
    PCFORT_FLOW flow = obj;

    return flow->flow_id != *flow_id;
}

static PFORT_FLOW fort_flow_get(PFORT_STAT stat, UINT64 flow_id, tommy_key_t flow_hash)
{
    return (PFORT_FLOW) fort_tommy_hashdyn_find_node(
            &stat->flows_map, &fort_flow_cmp, &flow_id, flow_hash);
}

static void fort_flow_free_add(PFORT_STAT stat, PFORT_FLOW flow)
{
    /* Add to free list */
    flow->next = stat->flow_free;
    stat->flow_free = flow;
}

/* The flow's proxy flags are changed under the stat's lock */
static void fort_flow_proxy_count_update(PFORT_STAT stat, UINT16 old_flags, UINT16 new_flags)
{
    const BOOL old_proxy = (old_flags & FORT_FLOW_PROXY_FLAGS) != 0;
    const BOOL new_proxy = (new_flags & FORT_FLOW_PROXY_FLAGS) != 0;

    if (old_proxy == new_proxy)
        return;

    if (new_proxy) {
        stat->flow_proxy_count++;
    } else {
        stat->flow_proxy_count--;
    }
}

static void fort_flow_drop(PFORT_STAT stat, PFORT_FLOW flow)
{
    tommy_hashdyn_remove_existing(&stat->flows_map, (tommy_hashdyn_node *) flow);

    const UINT16 old_flags = fort_flow_flags_set(flow, FORT_FLOW_DELETED, TRUE);

    fort_flow_proxy_count_update(stat, old_flags, /*new_flags=*/0);

#if defined(FORT_STAT_FLOW_FIND)
    if ((old_flags & FORT_FLOW_REAUTH_ADDED) != 0) {
        stat->flow_reauth_count--;
    }
#endif

    /* The flow of the active list is freed by its flush */
    if ((old_flags & FORT_FLOW_TRAF_PENDING) != 0) {
        stat->flow_active_count--;
        return;
    }

    fort_flow_free_add(stat, flow);
}

static void fort_flow_free(PFORT_STAT stat, PFORT_FLOW flow)
{
    fort_stat_proc_dec(stat, flow->opt.proc_index);

    fort_flow_drop(stat, flow);
}

static PFORT_FLOW fort_flow_new(PFORT_STAT stat, UINT64 flow_id, const tommy_key_t flow_hash)
{
    PFORT_FLOW flow;

    if (stat->flow_free != NULL) {
        flow = stat->flow_free;
        stat->flow_free = flow->next;
    } else {
        /* TODO: tommy_arrayof_insert_tail(): check calloc()'s result for NULL */
        flow = tommy_arrayof_insert_tail(&stat->flows);
    }

    tommy_hashdyn_insert(&stat->flows_map, (tommy_hashdyn_node *) flow, NULL, flow_hash);

    flow->flow_id = flow_id;
    flow->old_speed_limits = (FORT_SPEED_LIMIT_IDS) { 0 };
    flow->traf.v = 0;

    return flow;
}

typedef struct fort_flow_add_arg
{
    PFORT_STAT stat;
    PFORT_FLOW flow;
    PCFORT_CONF_META_CONN conn;
    PFORT_STAT_PROC proc;
    tommy_key_t flow_hash;
} FORT_FLOW_ADD_ARG, *PFORT_FLOW_ADD_ARG;

typedef const FORT_FLOW_ADD_ARG *PCFORT_FLOW_ADD_ARG;

inline static UCHAR fort_flow_speed_limit_flags(const FORT_SPEED_LIMIT_IDS speed_limits)
{
    return (speed_limits.in_limit_id != 0 ? FORT_FLOW_SPEED_LIMIT_IN : 0)
            | (speed_limits.out_limit_id != 0 ? FORT_FLOW_SPEED_LIMIT_OUT : 0);
}

/* The proxied flow isn't limited: its relay's flow is */
inline static FORT_SPEED_LIMIT_IDS fort_flow_conn_speed_limits(PCFORT_CONF_META_CONN conn)
{
    return conn->proxied ? (FORT_SPEED_LIMIT_IDS) { 0 } : conn->app.data.speed_limits;
}

/* The relay's connection is of its own IP version: the conn's one is of its original remote */
inline static BOOL fort_flow_conn_ip6(PCFORT_CONF_META_CONN conn)
{
    return conn->proxy_relay ? conn->relay_ip6 : conn->isIPv6;
}

inline static UINT16 fort_flow_conn_flags(PCFORT_CONF_META_CONN conn)
{
    return (conn->ip_proto == IPPROTO_TCP ? FORT_FLOW_TCP : 0)
            | (fort_flow_conn_ip6(conn) ? FORT_FLOW_IP6 : 0)
            | (conn->inbound ? FORT_FLOW_INBOUND : 0)
            | (conn->reason == FORT_CONN_REASON_ASK_ALLOWED ? FORT_FLOW_ASK_ALLOWED : 0)
            | (conn->sent_by_proc ? FORT_FLOW_SENT_BY_PROC : 0);
}

/* The proxied or relay's connection's remote is the original one */
FORT_API void fort_flow_conn_origin(PCFORT_CONF_META_CONN conn, PFORT_FLOW_ORIGIN origin)
{
    *origin = (FORT_FLOW_ORIGIN) {
        .sender_process_id = (conn->sent_by_proc || conn->proxy_relay) ? conn->process_id : 0,
    };

    if (!fort_conf_conn_proxy_origin(conn))
        return;

    origin->proxied = (UCHAR) conn->proxied;
    origin->proxy_relay = (UCHAR) conn->proxy_relay;
    origin->remote_ip6 = (UCHAR) conn->isIPv6;
    origin->remote = (FORT_FLOW_REMOTE) {
        .proxy_id = conn->proxy_id,
        .port = conn->remote_port,
        .ip = conn->remote_ip,
    };
}

inline static UINT16 fort_flow_origin_flags(PCFORT_FLOW_ORIGIN origin)
{
    return (origin->proxied ? FORT_FLOW_PROXIED : 0)
            | (origin->proxy_relay ? FORT_FLOW_PROXY_RELAY : 0)
            | (origin->remote_ip6 ? FORT_FLOW_ORIGIN_IP6 : 0);
}

inline static void fort_flow_opt_set(PCFORT_FLOW_ADD_ARG faa, UINT16 old_flags)
{
    PFORT_FLOW flow = faa->flow;
    PCFORT_CONF_META_CONN conn = faa->conn;

    const FORT_SPEED_LIMIT_IDS speed_limits = fort_flow_conn_speed_limits(conn);

    const UCHAR speed_limit = fort_flow_speed_limit_flags(speed_limits);

    FORT_FLOW_ORIGIN origin;
    fort_flow_conn_origin(conn, &origin);

    flow->opt.flags = speed_limit | fort_flow_conn_flags(conn) | fort_flow_origin_flags(&origin)
            | (old_flags & FORT_FLOW_ASK_ALLOWED) /* till its blocked reauthorization */
            | (old_flags & FORT_FLOW_TRAF_PENDING) /* in the active list */
            | (old_flags & FORT_FLOW_REAUTH_ADDED) /* till its deletion */
            | FORT_FLOW_CONN_LOGGED;

    fort_flow_proxy_count_update(faa->stat, old_flags, flow->opt.flags);

    flow->opt.proc_index = faa->proc->proc_index;

    flow->speed_limits = speed_limits;

    flow->origin = origin.remote; /* the sender's process is the flow's one */
}

inline static NTSTATUS fort_flow_add_new(PFORT_STAT stat, PFORT_FLOW_ADD_ARG faa)
{
    PCFORT_CONF_META_CONN conn = faa->conn;

    PFORT_FLOW flow = fort_flow_new(stat, conn->flow_id, faa->flow_hash);
    if (flow == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    faa->flow = flow;

    /* The flow's options are used by the classify callouts after the context's association */
    fort_flow_opt_set(faa, /*old_flags=*/0);

#if defined(FORT_STAT_FLOW_FIND)
    if (conn->is_reauth) {
        fort_flow_flags_set(flow, FORT_FLOW_REAUTH_ADDED, TRUE);
        stat->flow_reauth_count++;
    }
#endif

    NTSTATUS status = fort_flow_context_set(stat, flow, fort_flow_conn_ip6(conn));
    if (!NT_SUCCESS(status)) {
        /* The flow's process isn't referenced yet */
        fort_flow_drop(stat, flow);

        faa->flow = NULL;

        /* Can't remove existing context, because of possible deadlock */
        status = conn->is_reauth ? FORT_STATUS_FLOW_BLOCK : status;
    }

    return status;
}

inline static NTSTATUS fort_flow_add_old(
        PCFORT_CONF_META_CONN conn, PFORT_STAT_PROC proc, PFORT_FLOW_ADD_ARG faa, UINT16 old_flags)
{
    /* The reauthorized flow keeps its process's reference:
     * WFP takes the process ID from the socket's endpoint,
     * and the flow's handle isn't reused until the flow's deletion.
     */
    assert(faa->flow->opt.proc_index == proc->proc_index);

    const FORT_SPEED_LIMIT_IDS speed_limits = faa->flow->speed_limits;
    const FORT_SPEED_LIMIT_IDS new_speed_limits = fort_flow_conn_speed_limits(conn);

    /* Keep the changed Speed Limits: their queues may have the flow's packets */
    if (speed_limits.in_limit_id != new_speed_limits.in_limit_id
            || speed_limits.out_limit_id != new_speed_limits.out_limit_id) {

        faa->flow->old_speed_limits = speed_limits;
    }

    fort_flow_opt_set(faa, old_flags);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_flow_add(
        PFORT_STAT stat, PCFORT_CONF_META_CONN conn, PFORT_STAT_PROC proc, PFORT_FLOW_ASSOC assoc)
{
    const UINT64 flow_id = conn->flow_id;

    const tommy_key_t flow_hash = fort_flow_hash(flow_id);

    FORT_FLOW_ADD_ARG faa = {
        .stat = stat,
        .flow = fort_flow_get(stat, flow_id, flow_hash),
        .conn = conn,
        .proc = proc,
        .flow_hash = flow_hash,
    };

    if (faa.flow != NULL) {
        /* Before fort_flow_opt_set() sets them */
        const UINT16 old_flags = fort_flow_flags(faa.flow);

        assoc->conn_logged = (old_flags & FORT_FLOW_CONN_LOGGED) != 0;

        return fort_flow_add_old(conn, proc, &faa, old_flags);
    }

    const NTSTATUS status = fort_flow_add_new(stat, &faa);

    if (!NT_SUCCESS(status))
        return status;

    fort_stat_proc_inc(proc);

    return STATUS_SUCCESS;
}

FORT_API void fort_stat_open(PFORT_STAT stat)
{
    tommy_arrayof_init(&stat->procs, sizeof(FORT_STAT_PROC));
    tommy_hashdyn_init(&stat->procs_map);

    tommy_arrayof_init(&stat->flows, sizeof(FORT_FLOW));
    tommy_hashdyn_init(&stat->flows_map);

    KeInitializeSpinLock(&stat->lock);
}

FORT_API void fort_stat_close_flows(PFORT_STAT stat, BOOL wait_all)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);
    {
        const UCHAR flags = fort_stat_flags_set(stat, FORT_STAT_LOG, FALSE);

        if ((flags & FORT_STAT_CLOSED) == 0) {
            fort_stat_flags_set(stat, FORT_STAT_CLOSED, TRUE);

            InterlockedAdd(&stat->flow_closing_count, (LONG) tommy_hashdyn_count(&stat->flows_map));
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    int wait_msecs = 0;

    while (InterlockedAdd(&stat->flow_closing_count, 0) > 0) {
        KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);
        {
            fort_tommy_hashdyn_foreach_node_arg(&stat->flows_map, &fort_flow_context_remove, stat);
        }
        KeReleaseInStackQueuedSpinLock(&lock_queue);

        /* Don't wait for the flows, which can't be aborted on Windows 7 */
        if (!wait_all && wait_msecs >= FORT_STAT_CLOSE_FLOWS_TIMEOUT)
            break;

        /* Wait for asynchronously deleting flows */
        fort_thread_delay(FORT_STAT_CLOSE_FLOWS_DELAY);

        wait_msecs += FORT_STAT_CLOSE_FLOWS_DELAY;
    }
}

FORT_API void fort_stat_close(PFORT_STAT stat)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    tommy_arrayof_done(&stat->procs);
    tommy_hashdyn_done(&stat->procs_map);

    tommy_arrayof_done(&stat->flows);
    tommy_hashdyn_done(&stat->flows_map);

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

FORT_API void fort_stat_log_update(PFORT_STAT stat, BOOL log_stat)
{
    const UCHAR old_stat_flags = fort_stat_flags_set(stat, FORT_STAT_LOG, log_stat);

    if (log_stat || (old_stat_flags & FORT_STAT_LOG) == 0)
        return;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    /* Clear the processes' active list */
    fort_stat_traf_flush(stat, /*proc_count=*/FORT_PROC_COUNT_MAX, /*out=*/NULL);

    /* Clear the flows' active list */
    fort_stat_flows_traf_flush(stat, /*flow_count=*/MAXUINT32, /*out=*/NULL);

    /* Clear the processes' logged flag */
    fort_tommy_hashdyn_foreach_node_arg(&stat->procs_map, &fort_stat_proc_unlog_node, NULL);

    /* Clear the flows' logged flag */
    fort_tommy_hashdyn_foreach_node_arg(&stat->flows_map, &fort_flow_conn_unlog_node, NULL);

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

static NTSTATUS fort_flow_associate_proc(
        PFORT_STAT stat, UINT32 process_id, BOOL *is_new_proc, PFORT_STAT_PROC *proc)
{
    if ((fort_stat_flags(stat) & FORT_STAT_LOG) == 0)
        return FORT_STATUS_FLOW_SKIP;

    const tommy_key_t pid_hash = fort_stat_proc_hash(process_id);

    *proc = fort_stat_proc_get(stat, process_id, pid_hash);

    if (*proc == NULL) {
        *proc = fort_stat_proc_add(stat, process_id);

        if (*proc == NULL)
            return STATUS_INSUFFICIENT_RESOURCES;

        *is_new_proc = TRUE;
    }

    return STATUS_SUCCESS;
}

/* Takes the logging of the process's PROC_NEW with the connection's ps name */
inline static FORT_FLOW_PROC_LOG_TYPE fort_flow_associate_proc_log(
        PFORT_STAT_PROC proc, PCFORT_CONF_META_CONN conn)
{
    /* The PROC_NEW being written isn't followed by another one: they may be logged reordered */
    if (proc->proc_stat && !proc->proc_written)
        return FORT_FLOW_PROC_LOG_PENDING;

    if (fort_stat_proc_log_taken(proc, conn))
        return FORT_FLOW_PROC_LOG_WRITTEN;

    proc->proc_stat = TRUE;
    proc->proc_written = FALSE;
    proc->named = (UINT16) (conn->ps_name != NULL);

    return FORT_FLOW_PROC_LOG_NEW;
}

FORT_API NTSTATUS fort_flow_associate(
        PFORT_STAT stat, PCFORT_CONF_META_CONN conn, PFORT_FLOW_ASSOC assoc)
{
    NTSTATUS status;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    BOOL is_new_proc = FALSE;
    PFORT_STAT_PROC proc = NULL;
    status = fort_flow_associate_proc(stat, conn->process_id, &is_new_proc, &proc);

    /* Add flow */
    if (NT_SUCCESS(status)) {
        status = fort_flow_add(stat, conn, proc, assoc);

        if (NT_SUCCESS(status)) {
            assoc->proc_log = fort_flow_associate_proc_log(proc, conn);

            /* The not found (e.g. new) app's traffic is collected too */
            const FORT_APP_FLAGS app_flags = conn->app.data.flags;

            proc->log_stat = (app_flags.found == 0 || app_flags.log_stat);
        } else if (is_new_proc) {
            fort_stat_proc_free(stat, proc);
        }
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return status;
}

/* Returns the flow's old flags, 0 for a deleted flow */
static UINT16 fort_flow_id_flags_set(PFORT_STAT stat, UINT64 flow_id, UINT16 flags, BOOL on)
{
    const tommy_key_t flow_hash = fort_flow_hash(flow_id);

    UINT16 old_flags = 0;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);
    {
        PFORT_FLOW flow = fort_flow_get(stat, flow_id, flow_hash);
        if (flow != NULL) {
            old_flags = fort_flow_flags_set(flow, flags, on);
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return old_flags;
}

FORT_API BOOL fort_flow_ask_allowed(PFORT_STAT stat, UINT64 flow_id)
{
    const UINT16 flow_flags = fort_flow_id_flags_set(stat, flow_id, 0, TRUE);

    return (flow_flags & FORT_FLOW_ASK_ALLOWED) != 0;
}

static BOOL fort_flow_origin_locked(PFORT_STAT stat, UINT64 flow_id, PFORT_FLOW_ORIGIN origin)
{
    const tommy_key_t flow_hash = fort_flow_hash(flow_id);

    PFORT_FLOW flow = fort_flow_get(stat, flow_id, flow_hash);
    if (flow == NULL)
        return FALSE;

    const UINT16 flow_flags = fort_flow_flags(flow);

    if ((flow_flags & (FORT_FLOW_SENT_BY_PROC | FORT_FLOW_PROXY_RELAY)) != 0) {
        const FORT_STAT_PROC *proc = tommy_arrayof_ref(&stat->procs, flow->opt.proc_index);

        origin->sender_process_id = proc->process_id;
    }

    if ((flow_flags & FORT_FLOW_PROXY_FLAGS) != 0) {
        origin->proxied = (flow_flags & FORT_FLOW_PROXIED) != 0;
        origin->proxy_relay = (flow_flags & FORT_FLOW_PROXY_RELAY) != 0;
        origin->remote_ip6 = (flow_flags & FORT_FLOW_ORIGIN_IP6) != 0;
        origin->remote = flow->origin;
    }

    return fort_flow_origin_kept(origin);
}

FORT_API BOOL fort_flow_origin(PFORT_STAT stat, UINT64 flow_id, PFORT_FLOW_ORIGIN origin)
{
    BOOL kept;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);
    {
        kept = fort_flow_origin_locked(stat, flow_id, origin);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return kept;
}

static void fort_flow_proc_update(
        PFORT_STAT stat, UINT32 process_id, tommy_foreach_arg_func *proc_func, PVOID arg)
{
    const tommy_key_t pid_hash = fort_stat_proc_hash(process_id);

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);
    {
        PFORT_STAT_PROC proc = fort_stat_proc_get(stat, process_id, pid_hash);
        if (proc != NULL) {
            proc_func(arg, proc);
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

FORT_API void fort_flow_proc_written(PFORT_STAT stat, PCFORT_CONF_META_CONN conn)
{
    fort_flow_proc_update(stat, conn->process_id, &fort_stat_proc_written_node, (PVOID) conn);
}

FORT_API void fort_flow_proc_unlog(PFORT_STAT stat, UINT32 process_id)
{
    fort_flow_proc_update(stat, process_id, &fort_stat_proc_unlog_node, /*arg=*/NULL);
}

FORT_API void fort_flow_conn_unlog(PFORT_STAT stat, UINT64 flow_id)
{
    fort_flow_id_flags_set(stat, flow_id, FORT_FLOW_CONN_LOGGED, FALSE);
}

FORT_API void fort_flow_reauth_blocked(PFORT_STAT stat, UINT64 flow_id)
{
    fort_flow_id_flags_set(stat, flow_id, FORT_FLOW_CONN_LOGGED | FORT_FLOW_ASK_ALLOWED, FALSE);
}

static BOOL fort_flow_delete_closing(PFORT_STAT stat, PFORT_FLOW flow)
{
    if ((fort_stat_flags(stat) & FORT_STAT_CLOSED) != 0) {
        /* Don't remove the deleted flow's context on the next closing pass */
        fort_flow_flags_set(flow, FORT_FLOW_CONTEXT_REMOVED, TRUE);

        InterlockedDecrement(&stat->flow_closing_count);
        return TRUE;
    }
    return FALSE;
}

/* Gets the flow's bytes not flushed yet */
inline static void fort_flow_stat_get(PCFORT_FLOW flow, PFORT_FLOW_STAT flow_stat)
{
    flow_stat->flow_id = flow->flow_id;
    flow_stat->traf = flow->traf;
}

FORT_API BOOL fort_flow_delete(PFORT_STAT stat, UINT64 flowContext, PFORT_FLOW_STAT flow_stat)
{
    PFORT_FLOW flow = (PFORT_FLOW) flowContext;

    /* The flows aren't closed, when their contexts are removed by the stat's closing */
    if (fort_flow_delete_closing(stat, flow))
        return FALSE;

    BOOL logged = FALSE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    /* Double check for locked flows */
    if (!fort_flow_delete_closing(stat, flow)) {
        /* The service may know the flow by its CONN, even after its blocked reauthorization */
        logged = (fort_stat_flags(stat) & FORT_STAT_LOG) != 0;

        fort_flow_stat_get(flow, flow_stat);

        fort_flow_free(stat, flow);
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return logged;
}

/* Returns FALSE, when the bytes must be flushed before the overflow */
inline static BOOL fort_traf_fits(const FORT_TRAF *traf, UINT32 data_len, BOOL inbound)
{
    const UINT32 bytes = inbound ? traf->in_bytes : traf->out_bytes;

    return bytes <= MAXUINT32 - data_len;
}

inline static void fort_traf_add(PFORT_TRAF traf, UINT32 data_len, BOOL inbound)
{
    UINT32 *bytes = inbound ? &traf->in_bytes : &traf->out_bytes;

    *bytes += data_len;
}

inline static BOOL fort_stat_proc_traf_counted(const FORT_STAT_PROC *proc)
{
    return proc->proc_stat && proc->log_stat;
}

/* The service knows the flow by its CONN, and its reauthorization isn't blocked */
inline static BOOL fort_flow_traf_counted(PCFORT_FLOW flow)
{
    return (flow->opt.flags & FORT_FLOW_CONN_LOGGED) != 0;
}

/* Returns FALSE, when the process's or the flow's bytes must be flushed before the overflow */
inline static BOOL fort_flow_traf_fits(
        PFORT_STAT stat, PCFORT_FLOW flow, UINT32 data_len, BOOL inbound)
{
    const FORT_STAT_PROC *proc = tommy_arrayof_ref(&stat->procs, flow->opt.proc_index);

    if (fort_stat_proc_traf_counted(proc) && !fort_traf_fits(&proc->traf, data_len, inbound))
        return FALSE;

    return !fort_flow_traf_counted(flow) || fort_traf_fits(&flow->traf, data_len, inbound);
}

static void fort_flow_traf_add(PFORT_STAT stat, PFORT_FLOW flow, UINT32 data_len, BOOL inbound)
{
    PFORT_STAT_PROC proc = tommy_arrayof_ref(&stat->procs, flow->opt.proc_index);

    if (fort_stat_proc_traf_counted(proc)) {
        fort_traf_add(&proc->traf, data_len, inbound);

        fort_stat_proc_active_add(stat, proc);
    }

    if (fort_flow_traf_counted(flow)) {
        fort_traf_add(&flow->traf, data_len, inbound);

        fort_flow_active_add(stat, flow);
    }
}

static BOOL fort_flow_classify_locked(
        PFORT_STAT stat, PFORT_FLOW flow, UINT32 data_len, BOOL inbound)
{
    /* Nothing is counted before the classify's repeat after the flush */
    if (!fort_flow_traf_fits(stat, flow, data_len, inbound))
        return FALSE;

    fort_flow_traf_add(stat, flow, data_len, inbound);

    return TRUE;
}

FORT_API BOOL fort_flow_classify(PFORT_STAT stat, UINT64 flowContext, UINT32 data_len, BOOL inbound)
{
    if (data_len == 0)
        return TRUE;

    PFORT_FLOW flow = (PFORT_FLOW) flowContext;

    /* Counted by its relay's flow */
    if ((flow->opt.flags & FORT_FLOW_PROXIED) != 0)
        return TRUE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    const BOOL res = fort_flow_classify_locked(stat, flow, data_len, inbound);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return res;
}

#if defined(FORT_STAT_FLOW_FIND)
static PFORT_FLOW fort_flow_find_locked(PFORT_STAT stat, UINT64 flow_id)
{
    /* The flows deleted by the stat's closing stay in the map */
    if ((fort_stat_flags(stat) & FORT_STAT_CLOSED) != 0)
        return NULL;

    return fort_flow_get(stat, flow_id, fort_flow_hash(flow_id));
}

FORT_API UINT64 fort_flow_find(PFORT_STAT stat, UINT64 flow_id)
{
    if (!fort_stat_has_reauth_flows(stat))
        return 0;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    const UINT64 flowContext = (UINT64) fort_flow_find_locked(stat, flow_id);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return flowContext;
}

FORT_API BOOL fort_flow_classify_id(PFORT_STAT stat, UINT64 flow_id, UINT32 data_len, BOOL inbound)
{
    if (data_len == 0)
        return TRUE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &lock_queue);

    PFORT_FLOW flow = fort_flow_find_locked(stat, flow_id);

    const BOOL res = (flow == NULL) || fort_flow_classify_locked(stat, flow, data_len, inbound);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return res;
}
#endif

static void fort_stat_traf_flush_proc(PFORT_STAT stat, PFORT_STAT_PROC proc, PCHAR *out)
{
    PUINT32 out_proc = (PUINT32) *out;
    PFORT_TRAF out_traf = (PFORT_TRAF) (out_proc + 1);

    *out = (PCHAR) (out_traf + 1);

    /* Write bytes */
    *out_traf = proc->traf;

    /* Write process_id */
    *out_proc = proc->process_id
            /* The process is terminated */
            | (proc->refcount == 0 ? 1 : 0);
}

FORT_API void fort_stat_traf_flush(PFORT_STAT stat, UINT16 proc_count, PCHAR out)
{
    PFORT_STAT_PROC proc = stat->proc_active;

    for (; proc != NULL && proc_count != 0; --proc_count) {
        PFORT_STAT_PROC proc_next = proc->next_active;

        if (out != NULL) {
            fort_stat_traf_flush_proc(stat, proc, &out);
        }

        if (proc->refcount == 0) {
            /* The process is terminated */
            fort_stat_proc_free(stat, proc);
        } else {
            proc->active = FALSE;

            /* Clear process's bytes */
            proc->traf.v = 0;
        }

        proc = proc_next;

        stat->proc_active_count--;
    }

    stat->proc_active = proc;
}

static void fort_stat_traf_flush_flow(PFORT_STAT stat, PFORT_FLOW flow, PCHAR *out)
{
    FORT_FLOW_STAT flow_stat;
    fort_flow_stat_get(flow, &flow_stat);

    if (*out != NULL) {
        *out = fort_log_flow_stat_write(*out, &flow_stat);
    }

    /* Clear flow's bytes */
    flow->traf.v = 0;

    stat->flow_active_count--;
}

FORT_API void fort_stat_flows_traf_flush(PFORT_STAT stat, UINT32 flow_count, PCHAR out)
{
    PFORT_FLOW flow = stat->flow_active;

    while (flow != NULL) {
        const BOOL is_deleted = (flow->opt.flags & FORT_FLOW_DELETED) != 0;

        if (!is_deleted && flow_count == 0)
            break;

        PFORT_FLOW flow_next = flow->next_active;

        fort_flow_flags_set(flow, FORT_FLOW_TRAF_PENDING, FALSE);

        if (is_deleted) {
            /* The deleted flow's bytes are logged by its FLOW_CLOSED */
            fort_flow_free_add(stat, flow);
        } else {
            fort_stat_traf_flush_flow(stat, flow, &out);
            --flow_count;
        }

        flow = flow_next;
    }

    stat->flow_active = flow;
}
