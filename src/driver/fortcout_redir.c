/* Fort Firewall Redirect Callouts */

#include "fortcout_redir.h"

#include "common/fortconf_conn.h"
#include "common/fortguid.h"

#include "fortcnf.h"
#include "fortcnf_conf.h"
#include "fortcout.h"
#include "fortcout_ale.h"
#include "fortcoutarg.h"
#include "fortdev.h"
#include "fortstat.h"
#include "forttrace.h"

#define FORT_REDIRECT_POOL_TAG 'RwfF'

#define FORT_REDIRECT_LOOPBACK_IP4 0x7F000001 /* 127.0.0.1 */

typedef struct fort_redirect_field_index
{
    UCHAR flags;
    UCHAR remoteIp;
    UCHAR localPort;
    UCHAR remotePort;
    UCHAR ipProto;
    UCHAR appId;
} FORT_REDIRECT_FIELD_INDEX, *PFORT_REDIRECT_FIELD_INDEX;

typedef const FORT_REDIRECT_FIELD_INDEX *PCFORT_REDIRECT_FIELD_INDEX;

static const FORT_REDIRECT_FIELD_INDEX g_redirFieldsV4 = {
    .flags = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_FLAGS,
    .remoteIp = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_REMOTE_ADDRESS,
    .localPort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_LOCAL_PORT,
    .remotePort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_REMOTE_PORT,
    .ipProto = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_PROTOCOL,
    .appId = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_ALE_APP_ID,
};

static const FORT_REDIRECT_FIELD_INDEX g_redirFieldsV6 = {
    .flags = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_FLAGS,
    .remoteIp = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_REMOTE_ADDRESS,
    .localPort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_LOCAL_PORT,
    .remotePort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_REMOTE_PORT,
    .ipProto = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_PROTOCOL,
    .appId = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_ALE_APP_ID,
};

typedef struct fort_redirect_arg
{
    const FWPS_INCOMING_VALUES0 *inFixedValues;
    const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues;
    const void *classifyContext;
    const FWPS_FILTER1 *filter;
    FWPS_CLASSIFY_OUT0 *classifyOut;
    PCFORT_REDIRECT_FIELD_INDEX fi;
} FORT_REDIRECT_ARG, *PFORT_REDIRECT_ARG;

typedef const FORT_REDIRECT_ARG *PCFORT_REDIRECT_ARG;

/* 0 - absent: the relay's connection has no origin then */
inline static UINT64 fort_redirect_endpoint_handle(
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues)
{
    return FWPS_IS_METADATA_FIELD_PRESENT(
                   inMetaValues, FWPS_METADATA_FIELD_TRANSPORT_ENDPOINT_HANDLE)
            ? inMetaValues->transportEndpointHandle
            : 0;
}

/* The same connection's relay, else the oldest one (an expired one is older than the others) */
static PFORT_REDIRECT_RELAY fort_redirect_relay_slot(
        PFORT_REDIRECT redirect, UINT64 endpoint_handle)
{
    PFORT_REDIRECT_RELAY slot = &redirect->relays[0];

    for (int i = 0; i < FORT_REDIRECT_RELAYS_MAX; ++i) {
        PFORT_REDIRECT_RELAY relay = &redirect->relays[i];

        if (relay->endpoint_handle == endpoint_handle)
            return relay;

        if (relay->expire_time < slot->expire_time) {
            slot = relay;
        }
    }

    return slot;
}

static void fort_redirect_relay_add(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_PROXY_REDIRECT_CONTEXT ctx)
{
    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(inMetaValues);
    if (endpoint_handle == 0)
        return;

    const FORT_FLOW_ORIGIN origin = {
        .proxy_relay = TRUE,
        .remote_ip6 = ctx->is_ipv6,
        .remote_port = ctx->remote_port,
        .sender_process_id = ctx->process_id,
        .remote_ip = ctx->remote_ip,
    };

    const INT64 expire_time =
            (INT64) KeQueryInterruptTime() + (INT64) FORT_REDIRECT_RELAY_SECONDS * 10000000;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&redirect->lock, &lock_queue);

    PFORT_REDIRECT_RELAY relay = fort_redirect_relay_slot(redirect, endpoint_handle);

    relay->expire_time = expire_time;
    relay->endpoint_handle = endpoint_handle;
    relay->origin = origin;

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

/* Not removed by the lookup: the connection may be authorized twice */
FORT_API BOOL fort_redirect_relay_origin(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PFORT_FLOW_ORIGIN origin)
{
    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(inMetaValues);
    if (endpoint_handle == 0)
        return FALSE;

    const INT64 now = (INT64) KeQueryInterruptTime();

    BOOL found = FALSE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&redirect->lock, &lock_queue);

    for (int i = 0; i < FORT_REDIRECT_RELAYS_MAX; ++i) {
        PCFORT_REDIRECT_RELAY relay = &redirect->relays[i];

        if (relay->expire_time > now && relay->endpoint_handle == endpoint_handle) {
            *origin = relay->origin;
            found = TRUE;
            break;
        }
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return found;
}

inline static HANDLE fort_redirect_records(const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues)
{
    return FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_REDIRECT_RECORD_HANDLE)
            ? inMetaValues->redirectRecords
            : NULL;
}

FORT_API FWPS_CONNECTION_REDIRECT_STATE fort_redirect_state(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_PROXY_REDIRECT_CONTEXT *ctx)
{
    *ctx = NULL;

    const HANDLE records = fort_redirect_records(inMetaValues);

    if (records == NULL || redirect->handle == NULL)
        return FWPS_CONNECTION_NOT_REDIRECTED;

    void *context = NULL;
    const FWPS_CONNECTION_REDIRECT_STATE state =
            FwpsQueryConnectionRedirectState0(records, redirect->handle, &context);

    if (state == FWPS_CONNECTION_REDIRECTED_BY_SELF) {
        *ctx = context;
    }

    return state;
}

/* Also by the IPv4 loopback's whole network */
inline static BOOL fort_callout_redir_is_loopback(PCFORT_CONF_META_CONN conn, UINT32 classify_flags)
{
    if ((classify_flags & FWP_CONDITION_FLAG_IS_LOOPBACK) != 0)
        return TRUE;

    return !conn->isIPv6 && (conn->remote_ip.v4 >> 24) == 127;
}

static void fort_callout_redir_fill_conn(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn)
{
    PCFORT_REDIRECT_FIELD_INDEX fi = ra->fi;
    const FWPS_INCOMING_VALUE0 *values = ra->inFixedValues->incomingValue;

    conn->ip_proto = values[fi->ipProto].value.uint8;
    conn->local_port = values[fi->localPort].value.uint16;
    conn->remote_port = values[fi->remotePort].value.uint16;

    const FWP_VALUE0 remoteIp = values[fi->remoteIp].value;

    if (conn->isIPv6) {
        RtlCopyMemory(conn->remote_ip.v6.data, remoteIp.byteArray16, sizeof(ip6_addr_t));
    } else {
        conn->remote_ip.v4 = remoteIp.uint32;
    }

    const UINT32 classify_flags = values[fi->flags].value.uint32;

    conn->is_loopback = (UINT16) fort_callout_redir_is_loopback(conn, classify_flags);

    const FORT_CALLOUT_ARG ca = { .inMetaValues = ra->inMetaValues };

    fort_callout_ale_fill_meta_conn_proc(&ca, conn);
}

/* The redirect layer's metadata has no process path: its ALE_APP_ID has it */
inline static const FWP_BYTE_BLOB *fort_callout_redir_app_id(PCFORT_REDIRECT_ARG ra)
{
    const FWP_VALUE0 *value = &ra->inFixedValues->incomingValue[ra->fi->appId].value;

    if (value->type != FWP_BYTE_BLOB_TYPE)
        return NULL;

    const FWP_BYTE_BLOB *appId = value->byteBlob;

    return (appId != NULL && appId->size >= sizeof(WCHAR)) ? appId : NULL;
}

static UCHAR fort_callout_redir_app_proxy_id(
        PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref)
{
    const FWP_BYTE_BLOB *appId = fort_callout_redir_app_id(ra);
    if (appId == NULL)
        return 0;

    FWPS_INCOMING_METADATA_VALUES0 meta = *ra->inMetaValues;
    meta.currentMetadataValues |= FWPS_METADATA_FIELD_PROCESS_PATH;
    meta.processPath = (FWP_BYTE_BLOB *) appId;

    const FORT_CALLOUT_ARG ca = { .inMetaValues = &meta };

    const FORT_APP_DATA app_data = fort_callout_ale_conf_app_data(&ca, conn, conf_ref);

    return app_data.proxy_id;
}

static void fort_callout_redir_set_relay_address(
        SOCKADDR_STORAGE *address, BOOL isIPv6, UINT16 relay_port)
{
    const USHORT port = RtlUshortByteSwap(relay_port);

    if (isIPv6) {
        SOCKADDR_IN6 *sa = (SOCKADDR_IN6 *) address;
        RtlZeroMemory(&sa->sin6_addr, sizeof(sa->sin6_addr));
        sa->sin6_addr.u.Byte[15] = 1; /* [::1] */
        sa->sin6_port = port;
    } else {
        SOCKADDR_IN *sa = (SOCKADDR_IN *) address;
        sa->sin_addr.s_addr = RtlUlongByteSwap(FORT_REDIRECT_LOOPBACK_IP4);
        sa->sin_port = port;
    }
}

/* The context is freed by WFP */
static NTSTATUS fort_callout_redir_request(PCFORT_REDIRECT_ARG ra, UINT64 classifyHandle,
        PCFORT_PROXY_REDIRECT_CONTEXT ctx, UINT16 relay_port)
{
    FWPS_CONNECT_REQUEST0 *req = NULL;

    const NTSTATUS status = FwpsAcquireWritableLayerDataPointer0(
            classifyHandle, ra->filter->filterId, 0, (PVOID *) &req, ra->classifyOut);
    if (!NT_SUCCESS(status))
        return status;

    PFORT_PROXY_REDIRECT_CONTEXT req_ctx =
            fort_mem_alloc(sizeof(FORT_PROXY_REDIRECT_CONTEXT), FORT_REDIRECT_POOL_TAG);
    if (req_ctx == NULL) {
        FwpsApplyModifiedLayerData0(classifyHandle, req, 0);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlCopyMemory(req_ctx, ctx, sizeof(FORT_PROXY_REDIRECT_CONTEXT));

    fort_callout_redir_set_relay_address(&req->remoteAddressAndPort, ctx->is_ipv6, relay_port);

    req->localRedirectTargetPID = fort_device()->client_process_id;
    req->localRedirectHandle = fort_device()->redirect.handle;
    req->localRedirectContext = req_ctx;
    req->localRedirectContextSize = sizeof(FORT_PROXY_REDIRECT_CONTEXT);

    FwpsApplyModifiedLayerData0(classifyHandle, req, 0);

    FWPS_CLASSIFY_OUT0 *classifyOut = ra->classifyOut;
    classifyOut->actionType = FWP_ACTION_PERMIT;
    classifyOut->rights &= ~FWPS_RIGHT_ACTION_WRITE;

    return STATUS_SUCCESS;
}

/* Redirect the connection to the Service's proxy relay: a failed one is blocked by ALE auth */
static void fort_callout_redir_connect(
        PCFORT_REDIRECT_ARG ra, PCFORT_CONF_META_CONN conn, UCHAR proxy_id, UINT16 relay_port)
{
    FORT_PROXY_REDIRECT_CONTEXT ctx;
    RtlZeroMemory(&ctx, sizeof(ctx)); /* its padding is copied to the relay */

    ctx.is_ipv6 = (UCHAR) conn->isIPv6;
    ctx.proxy_id = proxy_id;
    ctx.remote_port = conn->remote_port;
    ctx.process_id = conn->process_id;
    ctx.remote_ip = conn->remote_ip;

    UINT64 classifyHandle = 0;
    NTSTATUS status = FwpsAcquireClassifyHandle0((void *) ra->classifyContext, 0, &classifyHandle);

    if (NT_SUCCESS(status)) {
        status = fort_callout_redir_request(ra, classifyHandle, &ctx, relay_port);

        FwpsReleaseClassifyHandle0(classifyHandle);
    }

    if (!NT_SUCCESS(status)) {
        LOG("Redirect: Error: %x\n", status);
    }
}

static void fort_callout_redir_check_conf(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    const UCHAR proxy_id = fort_callout_redir_app_proxy_id(ra, conn, conf_ref);
    if (proxy_id == 0)
        return;

    PCFORT_CONF_PROXIES proxies = &conf_ref->conf.proxies;

    const UINT16 relay_port = fort_conf_relay_port(proxies->relay_ports, conn->isIPv6);
    if (relay_port == 0)
        return; /* no relay: blocked by ALE auth */

    const FORT_CONF_CONN_FILTER filter = fort_callout_ale_conn_filter(conf_ref, conf_flags);

    if (fort_conf_conn_proxy_skipped(&filter, conn, proxy_id))
        return;

    fort_callout_redir_connect(ra, conn, proxy_id, relay_port);
}

static void fort_callout_redir_by_conf(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(device_conf);
    if (!conf_flags.proxy_enabled)
        return;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    fort_callout_redir_check_conf(ra, conn, conf_ref, conf_flags);

    fort_conf_ref_put(device_conf, conf_ref);
}

/* The relay's connection with the redirected connection's records */
inline static void fort_callout_redir_redirected(PCFORT_REDIRECT_ARG ra, PFORT_REDIRECT redirect,
        PCFORT_CONF_META_CONN conn, PCFORT_PROXY_REDIRECT_CONTEXT ctx)
{
    if (ctx == NULL || !conn->is_fort_service)
        return;

    fort_redirect_relay_add(redirect, ra->inMetaValues, ctx);
}

inline static BOOL fort_callout_redir_skipped(PCFORT_REDIRECT_ARG ra, PCFORT_CONF_META_CONN conn)
{
    if ((ra->classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) == 0)
        return TRUE;

    if (conn->ip_proto != IpProto_TCP)
        return TRUE; /* TCP only */

    return conn->is_loopback || conn->is_fort_service;
}

static void fort_callout_redir_check(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn)
{
    PFORT_REDIRECT redirect = &fort_device()->redirect;

    PCFORT_PROXY_REDIRECT_CONTEXT ctx;
    const FWPS_CONNECTION_REDIRECT_STATE state =
            fort_redirect_state(redirect, ra->inMetaValues, &ctx);

    if (state != FWPS_CONNECTION_NOT_REDIRECTED) {
        /* Redirected already: by the relay, or by another redirector (blocked by ALE auth) */
        fort_callout_redir_redirected(ra, redirect, conn, ctx);
        return;
    }

    if (fort_callout_redir_skipped(ra, conn))
        return;

    fort_callout_redir_by_conf(ra, conn);
}

// @CodeScene(disable:"Excess Number of Function Arguments")
static void NTAPI fort_callout_redir_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, void *layerData,
        const void *classifyContext, const FWPS_FILTER1 *filter, UINT64 flowContext,
        FWPS_CLASSIFY_OUT0 *classifyOut)
{
    UNUSED(layerData);
    UNUSED(flowContext);

    if ((classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) != 0) {
        fort_callout_classify_continue(classifyOut);
    }

    const BOOL isIPv6 = (inFixedValues->layerId == FWPS_LAYER_ALE_CONNECT_REDIRECT_V6);

    const FORT_REDIRECT_ARG ra = {
        .inFixedValues = inFixedValues,
        .inMetaValues = inMetaValues,
        .classifyContext = classifyContext,
        .filter = filter,
        .classifyOut = classifyOut,
        .fi = isIPv6 ? &g_redirFieldsV6 : &g_redirFieldsV4,
    };

    FORT_CONF_META_CONN conn = {
        .isIPv6 = isIPv6,
    };

    fort_callout_redir_fill_conn(&ra, &conn);

    fort_callout_redir_check(&ra, &conn);

    fort_callout_ale_conn_free(&conn);
}

static NTSTATUS NTAPI fort_callout_redir_notify(
        FWPS_CALLOUT_NOTIFY_TYPE notifyType, const GUID *filterKey, FWPS_FILTER1 *filter)
{
    UNUSED(notifyType);
    UNUSED(filterKey);
    UNUSED(filter);

    return STATUS_SUCCESS;
}

static const GUID *const g_redirCalloutKeys[FORT_REDIRECT_CALLOUT_IDS_COUNT] = {
    [FORT_REDIRECT_CONNECT4_ID] = &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V4,
    [FORT_REDIRECT_CONNECT6_ID] = &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V6,
};

static NTSTATUS fort_callout_redir_register(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    for (int i = 0; i < FORT_REDIRECT_CALLOUT_IDS_COUNT; ++i) {
        const FWPS_CALLOUT1 callout = {
            .calloutKey = *g_redirCalloutKeys[i],
            .classifyFn = &fort_callout_redir_classify,
            .notifyFn = &fort_callout_redir_notify,
        };

        const NTSTATUS status = FwpsCalloutRegister1(device, &callout, &redirect->callout_ids[i]);
        if (!NT_SUCCESS(status)) {
            LOG("Callout Redirect Register: Error: %x\n", status);
            /* The callout's index follows the stat ones' */
            TRACE(FORT_CALLOUT_REGISTER_ERROR, status, FORT_STAT_CALLOUT_IDS_COUNT + i, 0);
            return status;
        }
    }

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    KeInitializeSpinLock(&redirect->lock);

    const NTSTATUS status = FwpsRedirectHandleCreate0(&FORT_GUID_PROVIDER, 0, &redirect->handle);
    if (!NT_SUCCESS(status)) {
        LOG("Redirect Handle Create: Error: %x\n", status);
        /* The index after the redirect callouts' */
        TRACE(FORT_CALLOUT_REGISTER_ERROR, status,
                FORT_STAT_CALLOUT_IDS_COUNT + FORT_REDIRECT_CALLOUT_IDS_COUNT, 0);
        redirect->handle = NULL;
        return status;
    }

    return fort_callout_redir_register(redirect, device);
}

FORT_API void fort_callout_redir_remove(PFORT_REDIRECT redirect)
{
    for (int i = 0; i < FORT_REDIRECT_CALLOUT_IDS_COUNT; ++i) {
        fort_callout_unregister(&redirect->callout_ids[i]);
    }

    if (redirect->handle != NULL) {
        FwpsRedirectHandleDestroy0(redirect->handle);
        redirect->handle = NULL;
    }
}
