/* Fort Firewall Callouts */

#include "fortcout.h"

#include "common/fortguid.h"
#include "common/fortprov.h"

#include "fortcout_ale.h"
#include "fortcout_bind.h"
#include "fortcout_pkt.h"
#include "fortcout_redir.h"
#include "fortdbg.h"
#include "fortdev.h"
#include "forttrace.h"
#include "fortutl.h"

/* The registered provider's flags, which change its objects */
#define FORT_CALLOUT_PROV_RECREATE_MASK (FORT_DEVICE_BOOT_CONF_MASK | FORT_DEVICE_PROVIDER)

FORT_API void fort_callout_classify_block(FWPS_CLASSIFY_OUT0 *classifyOut)
{
    classifyOut->actionType = FWP_ACTION_BLOCK;
    classifyOut->rights &= ~FWPS_RIGHT_ACTION_WRITE;
}

FORT_API void fort_callout_classify_drop(FWPS_CLASSIFY_OUT0 *classifyOut)
{
    classifyOut->flags |= FWPS_CLASSIFY_OUT_FLAG_ABSORB;

    fort_callout_classify_block(classifyOut);
}

FORT_API void fort_callout_classify_permit(
        const FWPS_FILTER0 *filter, FWPS_CLASSIFY_OUT0 *classifyOut)
{
    classifyOut->actionType = FWP_ACTION_PERMIT;
    if ((filter->flags & FWPS_FILTER_FLAG_CLEAR_ACTION_RIGHT)) {
        classifyOut->rights &= ~FWPS_RIGHT_ACTION_WRITE;
    }
}

FORT_API void fort_callout_classify_permit_hard(FWPS_CLASSIFY_OUT0 *classifyOut)
{
    classifyOut->actionType = FWP_ACTION_PERMIT;
    classifyOut->rights &= ~FWPS_RIGHT_ACTION_WRITE;
}

FORT_API void fort_callout_classify_continue(FWPS_CLASSIFY_OUT0 *classifyOut)
{
    classifyOut->actionType = FWP_ACTION_CONTINUE;
}

FORT_API NTSTATUS fort_callout_request_begin(const void *classifyContext, UINT64 filterId,
        FWPS_CLASSIFY_OUT0 *classifyOut, PFORT_CALLOUT_REQUEST request)
{
    NTSTATUS status =
            FwpsAcquireClassifyHandle0((void *) classifyContext, 0, &request->classifyHandle);
    if (!NT_SUCCESS(status))
        return status;

    status = FwpsAcquireWritableLayerDataPointer0(
            request->classifyHandle, filterId, 0, &request->data, classifyOut);
    if (!NT_SUCCESS(status)) {
        FwpsReleaseClassifyHandle0(request->classifyHandle);
    }

    return status;
}

FORT_API void fort_callout_request_end(PCFORT_CALLOUT_REQUEST request)
{
    FwpsApplyModifiedLayerData0(request->classifyHandle, request->data, 0);

    FwpsReleaseClassifyHandle0(request->classifyHandle);
}

FORT_API void fort_callout_set_address_ip(
        SOCKADDR_STORAGE *address, BOOL isIPv6, const ip_addr_t *ip)
{
    if (isIPv6) {
        SOCKADDR_IN6 *sa = (SOCKADDR_IN6 *) address;
        RtlCopyMemory(&sa->sin6_addr, ip->v6.data, sizeof(sa->sin6_addr));
    } else {
        SOCKADDR_IN *sa = (SOCKADDR_IN *) address;
        sa->sin_addr.s_addr = RtlUlongByteSwap(ip->v4);
    }
}

static NTSTATUS NTAPI fort_callout_notify(
        FWPS_CALLOUT_NOTIFY_TYPE notifyType, const GUID *filterKey, FWPS_FILTER0 *filter)
{
    UNUSED(notifyType);
    UNUSED(filterKey);
    UNUSED(filter);

    return STATUS_SUCCESS;
}

static void NTAPI fort_callout_delete(UINT16 layerId, UINT32 calloutId, UINT64 flowContext)
{
    UNUSED(layerId);
    UNUSED(calloutId);
    UNUSED(flowContext);
}

#if defined(FORT_WIN7_COMPAT)
/* Windows 7 doesn't call the conditional callouts for a flow, whose context is set again */
#    define FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW 0
#else
#    define FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW FWP_CALLOUT_FLAG_CONDITIONAL_ON_FLOW
#endif

typedef struct fort_callout_register_args
{
    UINT32 flags;
    FWPS_CALLOUT_CLASSIFY_FN0 classifyFn;
    FWPS_CALLOUT_FLOW_DELETE_NOTIFY_FN0 flowDeleteFn;
    const GUID *key;
} FORT_CALLOUT_REGISTER_ARGS, *PFORT_CALLOUT_REGISTER_ARGS;

typedef const FORT_CALLOUT_REGISTER_ARGS *PCFORT_CALLOUT_REGISTER_ARGS;

static const FORT_CALLOUT_REGISTER_ARGS g_calloutArgs[FORT_STAT_CALLOUT_IDS_COUNT] = {
    [FORT_STAT_CONNECT4_ID] = { .classifyFn = &fort_callout_ale_classify,
            .key = &FORT_GUID_CALLOUT_CONNECT_V4 },
    [FORT_STAT_CONNECT6_ID] = { .classifyFn = &fort_callout_ale_classify,
            .key = &FORT_GUID_CALLOUT_CONNECT_V6 },
    [FORT_STAT_ACCEPT4_ID] = { .classifyFn = &fort_callout_ale_classify,
            .key = &FORT_GUID_CALLOUT_ACCEPT_V4 },
    [FORT_STAT_ACCEPT6_ID] = { .classifyFn = &fort_callout_ale_classify,
            .key = &FORT_GUID_CALLOUT_ACCEPT_V6 },
    [FORT_STAT_IN_TRANSPORT4_ID] = { FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW,
            &fort_callout_transport_classify, &fort_callout_flow_delete,
            &FORT_GUID_CALLOUT_IN_TRANSPORT_V4 },
    [FORT_STAT_IN_TRANSPORT6_ID] = { FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW,
            &fort_callout_transport_classify, &fort_callout_flow_delete,
            &FORT_GUID_CALLOUT_IN_TRANSPORT_V6 },
    [FORT_STAT_OUT_TRANSPORT4_ID] = { FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW,
            &fort_callout_transport_classify, &fort_callout_delete,
            &FORT_GUID_CALLOUT_OUT_TRANSPORT_V4 },
    [FORT_STAT_OUT_TRANSPORT6_ID] = { FORT_CALLOUT_FLAG_CONDITIONAL_ON_FLOW,
            &fort_callout_transport_classify, &fort_callout_delete,
            &FORT_GUID_CALLOUT_OUT_TRANSPORT_V6 },
    [FORT_STAT_IN_TRANSPORT_DISCARD4_ID] = { .classifyFn = &fort_callout_discard_classify,
            .key = &FORT_GUID_CALLOUT_IN_TRANSPORT_DISCARD_V4 },
    [FORT_STAT_IN_TRANSPORT_DISCARD6_ID] = { .classifyFn = &fort_callout_discard_classify,
            .key = &FORT_GUID_CALLOUT_IN_TRANSPORT_DISCARD_V6 },
    [FORT_STAT_IN_IPPACKET_DISCARD4_ID] = { .classifyFn = &fort_callout_discard_classify,
            .key = &FORT_GUID_CALLOUT_IN_IPPACKET_DISCARD_V4 },
    [FORT_STAT_IN_IPPACKET_DISCARD6_ID] = { .classifyFn = &fort_callout_discard_classify,
            .key = &FORT_GUID_CALLOUT_IN_IPPACKET_DISCARD_V6 },
};

static NTSTATUS fort_callout_register(
        PDEVICE_OBJECT device, PCFORT_CALLOUT_REGISTER_ARGS rca, PUINT32 calloutId)
{
    const FWPS_CALLOUT0 callout = {
        .calloutKey = *rca->key,
        .flags = rca->flags,
        .classifyFn = rca->classifyFn,
        .notifyFn = &fort_callout_notify,
        .flowDeleteFn = rca->flowDeleteFn,
    };

    return FwpsCalloutRegister0(device, &callout, calloutId);
}

static NTSTATUS NTAPI fort_callout_redirect_notify(
        FWPS_CALLOUT_NOTIFY_TYPE notifyType, const GUID *filterKey, FWPS_FILTER1 *filter)
{
    UNUSED(notifyType);
    UNUSED(filterKey);
    UNUSED(filter);

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_callout_register_redirect(
        PDEVICE_OBJECT device, PCFORT_REDIRECT_CALLOUT rc, PUINT32 calloutId, UINT32 index)
{
    const FWPS_CALLOUT1 callout = {
        .calloutKey = *rc->key,
        .classifyFn = rc->classifyFn,
        .notifyFn = &fort_callout_redirect_notify,
    };

    const NTSTATUS status = FwpsCalloutRegister1(device, &callout, calloutId);
    if (!NT_SUCCESS(status)) {
        LOG("Callout Redirect Register: Error: %x\n", status);
        TRACE(FORT_CALLOUT_REGISTER_ERROR, status, index, 0);
    }

    return status;
}

FORT_API NTSTATUS fort_callout_install(PDEVICE_OBJECT device)
{
    FORT_CHECK_STACK(FORT_CALLOUT_INSTALL);

    PFORT_STAT stat = &fort_device()->stat;

    for (int i = 0; i < FORT_STAT_CALLOUT_IDS_COUNT; ++i) {
        const NTSTATUS status =
                fort_callout_register(device, &g_calloutArgs[i], &stat->callout_ids[i]);
        if (!NT_SUCCESS(status)) {
            LOG("Callout Register: Error: %x\n", status);
            TRACE(FORT_CALLOUT_REGISTER_ERROR, status, i, 0);
            return status;
        }
    }

#if !defined(FORT_WIN7_COMPAT)
    fort_callout_redir_install(&fort_device()->redirect, device);
#endif

    fort_callout_bind_install(&fort_device()->bind, device);

    return STATUS_SUCCESS;
}

FORT_API void fort_callout_unregister(PUINT32 calloutId)
{
    /* Wait for the asynchronously deleting flow contexts */
    while (FwpsCalloutUnregisterById0(*calloutId) == STATUS_DEVICE_BUSY) {
        fort_thread_delay(/*msecs=*/50);
    }

    *calloutId = 0;
}

FORT_API void fort_callout_remove(void)
{
    FORT_CHECK_STACK(FORT_CALLOUT_REMOVE);

    PFORT_STAT stat = &fort_device()->stat;

    fort_callout_bind_remove(&fort_device()->bind);

#if !defined(FORT_WIN7_COMPAT)
    fort_callout_redir_remove(&fort_device()->redirect);
#endif

    for (int i = 0; i < FORT_STAT_CALLOUT_IDS_COUNT; ++i) {
        fort_callout_unregister(&stat->callout_ids[i]);
    }
}

inline static NTSTATUS fort_callout_force_reauth_prov_recreate(
        HANDLE engine, const FORT_CONF_FLAGS conf_flags, UINT32 changed_flags)
{
    if ((changed_flags & FORT_CALLOUT_PROV_RECREATE_MASK) == 0)
        return STATUS_SUCCESS;

    const FORT_PROV_BOOT_CONF boot_conf = {
        .boot_filter = conf_flags.boot_filter,
        .filter_locals = conf_flags.filter_locals,
        .stealth_mode = conf_flags.stealth_mode,
    };

    return fort_prov_reregister(engine, boot_conf);
}

inline static NTSTATUS fort_callout_force_reauth_prov_conf_filters(
        HANDLE engine, UINT32 prov_flags, UINT32 changed_flags)
{
    /* The provider's re-registration deletes the conf's filters too */
    if (changed_flags == 0)
        return STATUS_SUCCESS;

    fort_prov_flow_unregister(engine);
    fort_prov_redirect_unregister(engine);
    fort_prov_closure_unregister(engine);
    fort_prov_bind_unregister(engine);

    NTSTATUS status;

    if ((prov_flags & FORT_DEVICE_FLOW_FILTERS) && (status = fort_prov_flow_register(engine)))
        return status;

    if ((prov_flags & FORT_DEVICE_REDIRECT_FILTERS)
            && (status = fort_prov_redirect_register(engine)))
        return status;

    if ((prov_flags & FORT_DEVICE_CLOSURE_FILTERS) && (status = fort_prov_closure_register(engine)))
        return status;

    if ((prov_flags & FORT_DEVICE_BIND_FILTERS) && (status = fort_prov_bind_register(engine)))
        return status;

    return STATUS_SUCCESS;
}

inline static NTSTATUS fort_callout_force_reauth_prov_filters(
        HANDLE engine, const FORT_CONF_FLAGS conf_flags, UINT32 prov_flags, UINT32 changed_flags)
{
    NTSTATUS status;

    /* Check provider filters */
    status = fort_callout_force_reauth_prov_recreate(engine, conf_flags, changed_flags);
    if (status != 0)
        return status;

    /* Check the conf's filters */
    status = fort_callout_force_reauth_prov_conf_filters(engine, prov_flags, changed_flags);
    if (status != 0)
        return status;

    /* Force reauth filter */
    fort_prov_reauth(engine);

    return STATUS_SUCCESS;
}

inline static NTSTATUS fort_callout_force_reauth_prov(const FORT_CONF_FLAGS conf_flags)
{
    NTSTATUS status;

    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    /* Compare with the registered provider's state, so the failed changes are retried */
    const UINT32 prov_flags = fort_device_prov_flags_by_conf(device_conf, conf_flags);
    const UINT32 changed_flags =
            (fort_device_flags(device_conf) & FORT_DEVICE_PROV_MASK) ^ prov_flags;

    HANDLE engine;
    status = fort_prov_trans_open(&engine);
    if (!NT_SUCCESS(status))
        return status;

    status = fort_callout_force_reauth_prov_filters(engine, conf_flags, prov_flags, changed_flags);

    status = fort_prov_trans_close(engine, status);

    if (NT_SUCCESS(status)) {
        fort_device_prov_flags_set(device_conf, prov_flags);
    } else if ((changed_flags & FORT_CALLOUT_PROV_RECREATE_MASK) != 0) {
        /* The re-registration's deletions may be committed */
        fort_device_prov_flags_set(device_conf, /*prov_flags=*/0);
    }

    return status;
}

static NTSTATUS fort_callout_force_reauth_locked(void)
{
    NTSTATUS status;

    const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(&fort_device()->conf);

    /* Handle log_stat */
    fort_stat_log_update(&fort_device()->stat, conf_flags.log_stat);

    /* Run the log_timer */
    fort_timer_set_running(&fort_device()->log_timer, /*run=*/conf_flags.log_stat);

    /* Reauth provider filters */
    status = fort_callout_force_reauth_prov(conf_flags);

    if (!NT_SUCCESS(status)) {
        LOG("Callout Reauth: Error: %x\n", status);
        TRACE(FORT_CALLOUT_CALLOUT_REAUTH_ERROR, status, 0, 0);
    }

    /* Reauthorize the pending connections of the decided Apps */
    fort_pending_reauth(&fort_device()->pending);

    return status;
}

FORT_API NTSTATUS fort_callout_force_reauth(void)
{
    FORT_CHECK_STACK(FORT_CALLOUT_FORCE_REAUTH);

    PRKMUTEX mutex = &fort_device()->reauth_mutex;

    /* The conf's flags are read under the mutex too, so the last reauth applies the last conf.
     * Not a fast mutex: the WFP management functions need the PASSIVE_LEVEL */
    KeWaitForSingleObject(mutex, Executive, KernelMode, /*alertable=*/FALSE, /*timeout=*/NULL);

    const NTSTATUS status = fort_callout_force_reauth_locked();

    KeReleaseMutex(mutex, /*wait=*/FALSE);

    return status;
}

inline static void fort_callout_update_system_time(
        PFORT_STAT stat, PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    LARGE_INTEGER system_time;
    KeQuerySystemTime(&system_time);

    if (stat->system_time.QuadPart == system_time.QuadPart)
        return;

    stat->system_time = system_time;

    const INT64 unix_time = fort_system_to_unix_time(system_time.QuadPart);

    const UCHAR old_stat_flags = fort_stat_flags_set(stat, FORT_STAT_SYSTEM_TIME_CHANGED, FALSE);
    const BOOL system_time_changed = (old_stat_flags & FORT_STAT_SYSTEM_TIME_CHANGED) != 0;

    fort_buffer_system_time_write_locked(buf, irp_info, unix_time, system_time_changed);
}

/* Returns NULL on the buffer's error */
static PCHAR fort_callout_flush_prepare(PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, UINT32 len)
{
    PCHAR out;

    const NTSTATUS status = fort_buffer_prepare(buf, len, &out, irp_info);
    if (!NT_SUCCESS(status)) {
        LOG("Callout Timer: Error: %x\n", status);
        TRACE(FORT_CALLOUT_CALLOUT_TIMER_ERROR, status, 0, 0);
        return NULL;
    }

    return out;
}

inline static void fort_callout_flush_stat_traf(
        PFORT_STAT stat, PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    while (stat->proc_active_count != 0) {
        const UINT16 proc_count = (stat->proc_active_count < FORT_LOG_STAT_BUFFER_PROC_COUNT)
                ? stat->proc_active_count
                : FORT_LOG_STAT_BUFFER_PROC_COUNT;

        PCHAR out = fort_callout_flush_prepare(buf, irp_info, FORT_LOG_STAT_SIZE(proc_count));
        if (out == NULL)
            break;

        fort_log_stat_traf_header_write(out, proc_count);

        fort_stat_traf_flush(stat, proc_count, out + FORT_LOG_STAT_HEADER_SIZE);
    }
}

/* Returns NULL on the buffer's error */
inline static PCHAR fort_callout_flush_flows_prepare(
        PFORT_BUFFER buf, PFORT_IRP_INFO irp_info, UINT16 flow_count)
{
    PCHAR p = fort_callout_flush_prepare(buf, irp_info, FORT_LOG_FLOW_TRAF_SIZE(flow_count));
    if (p == NULL)
        return NULL;

    fort_log_flow_traf_header_write(p, flow_count);

    return p + FORT_LOG_FLOW_TRAF_HEADER_SIZE;
}

/* The tick's FLOW_TRAF portions end by a shorter one: an empty one, if needed */
inline static void fort_callout_flush_flows_traf(
        PFORT_STAT stat, PFORT_BUFFER buf, PFORT_IRP_INFO irp_info)
{
    UINT16 flow_count;

    do {
        flow_count = (stat->flow_active_count < FORT_LOG_FLOW_TRAF_BUFFER_FLOW_COUNT)
                ? (UINT16) stat->flow_active_count
                : FORT_LOG_FLOW_TRAF_BUFFER_FLOW_COUNT;

        PCHAR out = fort_callout_flush_flows_prepare(buf, irp_info, flow_count);
        if (out == NULL)
            break;

        /* An empty portion frees only the deleted flows */
        fort_stat_flows_traf_flush(stat, flow_count, out);
    } while (flow_count == FORT_LOG_FLOW_TRAF_BUFFER_FLOW_COUNT);
}

FORT_API void fort_callout_timer(void)
{
    FORT_CHECK_STACK(FORT_CALLOUT_TIMER);

    PFORT_BUFFER buf = &fort_device()->buffer;
    PFORT_STAT stat = &fort_device()->stat;

    FORT_IRP_INFO irp_info = { .irp = NULL };

    /* Called also by the packet's classify at PASSIVE level, so the locks raise the IRQL */

    /* Lock buffer */
    KLOCK_QUEUE_HANDLE buf_lock_queue;
    KeAcquireInStackQueuedSpinLock(&buf->lock, &buf_lock_queue);

    /* Lock stat */
    KLOCK_QUEUE_HANDLE stat_lock_queue;
    KeAcquireInStackQueuedSpinLock(&stat->lock, &stat_lock_queue);

    /* Get current Unix time */
    fort_callout_update_system_time(stat, buf, &irp_info);

    /* Flush traffic statistics */
    fort_callout_flush_stat_traf(stat, buf, &irp_info);

    /* Flush the flows' bytes */
    fort_callout_flush_flows_traf(stat, buf, &irp_info);

    /* Unlock stat */
    KeReleaseInStackQueuedSpinLock(&stat_lock_queue);

    /* Flush pending buffer */
    if (irp_info.irp == NULL) {
        fort_buffer_flush_pending(buf, &irp_info);
    }

    /* Unlock buffer */
    KeReleaseInStackQueuedSpinLock(&buf_lock_queue);

    fort_buffer_irp_complete(&irp_info, STATUS_SUCCESS);
}
