/* Fort Firewall Redirect Callouts */

#include "fortcout_redir.h"

#include "common/fortcmnutl.h"
#include "common/fortconf_conn.h"
#include "common/fortconf_proxy.h"
#include "common/fortguid.h"

#include "fortbuf.h"
#include "fortcnf.h"
#include "fortcnf_conf.h"
#include "fortcnf_host.h"
#include "fortcout.h"
#include "fortcout_ale.h"
#include "fortcoutarg.h"
#include "fortdbg.h"
#include "fortdev.h"
#include "fortstat.h"
#include "forttrace.h"

#define FORT_REDIRECT_POOL_TAG 'RwfF'

typedef struct fort_redirect_field_index
{
    UCHAR flags;
    UCHAR localIp;
    UCHAR remoteIp;
    UCHAR localPort;
    UCHAR remotePort;
    UCHAR ipProto;
    UCHAR appId;
} FORT_REDIRECT_FIELD_INDEX, *PFORT_REDIRECT_FIELD_INDEX;

typedef const FORT_REDIRECT_FIELD_INDEX *PCFORT_REDIRECT_FIELD_INDEX;

static const FORT_REDIRECT_FIELD_INDEX g_redirFieldsV4 = {
    .flags = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_FLAGS,
    .localIp = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_LOCAL_ADDRESS,
    .remoteIp = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_REMOTE_ADDRESS,
    .localPort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_LOCAL_PORT,
    .remotePort = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_REMOTE_PORT,
    .ipProto = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_PROTOCOL,
    .appId = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_ALE_APP_ID,
};

static const FORT_REDIRECT_FIELD_INDEX g_redirFieldsV6 = {
    .flags = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_FLAGS,
    .localIp = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_LOCAL_ADDRESS,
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

typedef enum FORT_REDIRECT_AUTH {
    FORT_REDIRECT_AUTH_ALE = 0, /* decided by ALE auth */
    FORT_REDIRECT_AUTH_ALLOWED, /* the UDP socket's other destination: no ALE auth of it */
    FORT_REDIRECT_AUTH_BLOCKED, /* not redirected: blocked by its ALE auth */
} FORT_REDIRECT_AUTH;

/* The program's UDP connection's destination at its redirect */
typedef enum FORT_REDIRECT_DEST {
    FORT_REDIRECT_DEST_FIRST = 0, /* authorized by ALE auth */
    FORT_REDIRECT_DEST_OTHER, /* the socket is bound to another one: no ALE auth of it */
    FORT_REDIRECT_DEST_NONE, /* no room for the socket's endpoint, or the socket isn't known */
} FORT_REDIRECT_DEST;

FORT_API UINT64 fort_redirect_endpoint_handle(const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues)
{
    return FWPS_IS_METADATA_FIELD_PRESENT(
                   inMetaValues, FWPS_METADATA_FIELD_TRANSPORT_ENDPOINT_HANDLE)
            ? inMetaValues->transportEndpointHandle
            : 0;
}

#define fort_redirect_endpoint_hash(id) ((tommy_hash_t) tommy_inthash_u64(id))

static int fort_redirect_endpoint_cmp(const void *arg, const void *elem)
{
    const UINT64 endpoint_handle = *((const UINT64 *) arg);
    PCFORT_REDIRECT_ENDPOINT endpoint = elem;

    return endpoint->endpoint_handle != endpoint_handle;
}

static void fort_redirect_endpoint_del(PFORT_REDIRECT redirect, PFORT_REDIRECT_ENDPOINT endpoint)
{
    tommy_hashdyn_remove_existing(&redirect->endpoints_map, &endpoint->node);

    if (!endpoint->bound) {
        tommy_list_remove_existing(&redirect->expire_endpoints, &endpoint->expire_node);
    }

    --redirect->endpoints_counts[endpoint->relay];

    fort_tommy_list_insert_tail(&redirect->free_endpoints, &endpoint->node);
}

static void fort_redirect_endpoints_purge(PFORT_REDIRECT redirect, INT64 now)
{
    tommy_node *node;

    while ((node = tommy_list_head(&redirect->expire_endpoints)) != NULL) {
        PFORT_REDIRECT_ENDPOINT endpoint = node->data;

        if (endpoint->expire_time > now)
            break;

        fort_redirect_endpoint_del(redirect, endpoint);
    }
}

/* The connection's endpoint, NULL when absent. It's returned under the redirect's lock, the expired
 * endpoints purged: the caller releases the lock */
static PFORT_REDIRECT_ENDPOINT fort_redirect_endpoint_lock_find(
        PFORT_REDIRECT redirect, UINT64 endpoint_handle, PKLOCK_QUEUE_HANDLE lock_queue)
{
    const tommy_hash_t hash = fort_redirect_endpoint_hash(endpoint_handle);

    KeAcquireInStackQueuedSpinLock(&redirect->lock, lock_queue);

    fort_redirect_endpoints_purge(redirect, (INT64) KeQueryInterruptTime());

    return tommy_hashdyn_search(
            &redirect->endpoints_map, &fort_redirect_endpoint_cmp, &endpoint_handle, hash);
}

/* The socket's new endpoint, neither expiring nor bound yet */
static PFORT_REDIRECT_ENDPOINT fort_redirect_endpoint_new(
        PFORT_REDIRECT redirect, UINT64 endpoint_handle, BOOL relay)
{
    PFORT_REDIRECT_ENDPOINT endpoint;

    tommy_node *node = tommy_list_tail(&redirect->free_endpoints);
    if (node != NULL) {
        tommy_list_remove_existing(&redirect->free_endpoints, node);
        endpoint = (PFORT_REDIRECT_ENDPOINT) node;
    } else {
        endpoint = tommy_arrayof_insert_tail(&redirect->endpoints);
    }

    RtlZeroMemory(endpoint, sizeof(FORT_REDIRECT_ENDPOINT));

    endpoint->relay = (UCHAR) relay;
    endpoint->endpoint_handle = endpoint_handle;

    tommy_hashdyn_insert(&redirect->endpoints_map, &endpoint->node, endpoint,
            fort_redirect_endpoint_hash(endpoint_handle));

    ++redirect->endpoints_counts[relay];

    return endpoint;
}

FORT_API void fort_redirect_context_origin(
        PCFORT_PROXY_REDIRECT_CONTEXT ctx, BOOL relay, PFORT_FLOW_ORIGIN origin)
{
    *origin = (FORT_FLOW_ORIGIN) {
        .proxied = !relay,
        .proxy_relay = relay,
        .remote_ip6 = ctx->is_ipv6,
        .sender_process_id = relay ? ctx->process_id : 0,
        .remote = {
            .proxy_id = ctx->proxy_id,
            .port = ctx->remote_port,
            .ip = ctx->remote_ip,
        },
    };
}

/* The master's proxy relay listens on the loopback */
static void fort_redirect_relay_ip(BOOL isIPv6, ip_addr_t *ip)
{
    RtlZeroMemory(ip, sizeof(ip_addr_t));

    if (isIPv6) {
        ip->v6.hi64 = FORT_CONF_LOOPBACK_IP6_HI64;
    } else {
        ip->v4 = FORT_CONF_LOOPBACK_IP4;
    }
}

/* The relay's connection goes to the proxy, the program's one is redirected to the relay_port */
static void fort_redirect_endpoint_remote(
        PFORT_REDIRECT_ENDPOINT endpoint, PCFORT_CONF_META_CONN conn, UINT16 relay_port)
{
    endpoint->remote_ip6 = (UCHAR) conn->isIPv6;

    if (relay_port == 0) {
        endpoint->remote_port = conn->remote_port;
        endpoint->remote_ip = conn->remote_ip;
    } else {
        endpoint->remote_port = relay_port;
        fort_redirect_relay_ip(conn->isIPv6, &endpoint->remote_ip);
    }
}

/* The endpoint's or the origin's remote is the connection's */
inline static BOOL fort_redirect_remote_equal(
        BOOL remote_ip6, UINT16 remote_port, const ip_addr_t *remote_ip, PCFORT_CONF_META_CONN conn)
{
    if (remote_ip6 != conn->isIPv6 || remote_port != conn->remote_port)
        return FALSE;

    if (!remote_ip6) {
        return remote_ip->v4 == conn->remote_ip.v4;
    }

    return fort_ip6_cmp(&remote_ip->v6, &conn->remote_ip.v6) == 0;
}

/* The remote tells another socket of a reused endpoint handle */
inline static BOOL fort_redirect_endpoint_equal(
        PCFORT_REDIRECT_ENDPOINT endpoint, PCFORT_CONF_META_CONN conn)
{
    return fort_redirect_remote_equal(
            endpoint->remote_ip6, endpoint->remote_port, &endpoint->remote_ip, conn);
}

inline static BOOL fort_redirect_origin_equal(
        const FORT_FLOW_ORIGIN *origin, PCFORT_CONF_META_CONN conn)
{
    return fort_redirect_remote_equal(
            origin->remote_ip6, origin->remote.port, &origin->remote.ip, conn);
}

/* The relay's connection to a non-local proxy has the original remote at the ALE auth's pass
 * honoring the policy (FWP_CONDITION_FLAG_IS_HONORING_POLICY_AUTHORIZE) */
inline static BOOL fort_redirect_endpoint_conn_equal(
        PCFORT_REDIRECT_ENDPOINT endpoint, PCFORT_CONF_META_CONN conn)
{
    return fort_redirect_endpoint_equal(endpoint, conn)
            || (endpoint->relay && fort_redirect_origin_equal(&endpoint->origin, conn));
}

/* The program's UDP socket's bound endpoint keeps its first destination's origin */
static FORT_REDIRECT_DEST fort_redirect_endpoint_dest(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_CONF_META_CONN conn)
{
    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(inMetaValues);
    if (endpoint_handle == 0)
        return FORT_REDIRECT_DEST_NONE;

    FORT_REDIRECT_DEST dest = FORT_REDIRECT_DEST_FIRST;

    KLOCK_QUEUE_HANDLE lock_queue;
    PCFORT_REDIRECT_ENDPOINT endpoint =
            fort_redirect_endpoint_lock_find(redirect, endpoint_handle, &lock_queue);

    if (endpoint == NULL) {
        if (redirect->endpoints_counts[/*relay=*/0] >= FORT_REDIRECT_ENDPOINTS_MAX) {
            dest = FORT_REDIRECT_DEST_NONE;
        }
    } else if (endpoint->bound && !fort_redirect_origin_equal(&endpoint->origin, conn)) {
        dest = FORT_REDIRECT_DEST_OTHER;
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return dest;
}

/* Replaces the socket's expiring endpoint: NULL when it's bound to the socket, or when the
 * endpoints of its kind are too many */
static PFORT_REDIRECT_ENDPOINT fort_redirect_endpoint_expiring(PFORT_REDIRECT redirect,
        PFORT_REDIRECT_ENDPOINT endpoint, UINT64 endpoint_handle, BOOL relay)
{
    if (endpoint != NULL) {
        if (endpoint->bound)
            return NULL;

        fort_redirect_endpoint_del(redirect, endpoint);
    }

    if (redirect->endpoints_counts[relay] >= FORT_REDIRECT_ENDPOINTS_MAX)
        return NULL;

    endpoint = fort_redirect_endpoint_new(redirect, endpoint_handle, relay);

    endpoint->expire_time =
            (INT64) KeQueryInterruptTime() + (INT64) FORT_REDIRECT_ENDPOINT_SECONDS * 10000000;
    tommy_list_insert_tail(&redirect->expire_endpoints, &endpoint->expire_node, endpoint);

    return endpoint;
}

/* The socket's endpoint till ALE auth binds it to the socket.
 * relay_port: the program's connection's redirect target, 0 for the relay's own connection.
 * Not added, the connection isn't known to ALE auth and is blocked */
static void fort_redirect_endpoint_add(PCFORT_REDIRECT_ARG ra, PCFORT_CONF_META_CONN conn,
        PCFORT_PROXY_REDIRECT_CONTEXT ctx, UINT16 relay_port)
{
    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(ra->inMetaValues);
    if (endpoint_handle == 0)
        return;

    PFORT_REDIRECT redirect = &fort_device()->redirect;

    const BOOL relay = (relay_port == 0);

    KLOCK_QUEUE_HANDLE lock_queue;
    PFORT_REDIRECT_ENDPOINT endpoint =
            fort_redirect_endpoint_lock_find(redirect, endpoint_handle, &lock_queue);

    endpoint = fort_redirect_endpoint_expiring(redirect, endpoint, endpoint_handle, relay);
    if (endpoint != NULL) {
        fort_redirect_endpoint_remote(endpoint, conn, relay_port);
        fort_redirect_context_origin(ctx, relay, &endpoint->origin);
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

FORT_API void fort_redirect_endpoint_bind(
        PFORT_REDIRECT redirect, UINT64 endpoint_handle, PCFORT_CONF_META_CONN conn)
{
    FORT_FLOW_ORIGIN origin;
    fort_flow_conn_origin(conn, &origin);

    KLOCK_QUEUE_HANDLE lock_queue;
    PFORT_REDIRECT_ENDPOINT endpoint =
            fort_redirect_endpoint_lock_find(redirect, endpoint_handle, &lock_queue);

    if (endpoint == NULL) {
        /* Expired by a long Ask: of no remote, its flow's reauthorization has the origin */
        endpoint = fort_redirect_endpoint_new(redirect, endpoint_handle, /*relay=*/FALSE);
    } else if (!endpoint->bound) {
        tommy_list_remove_existing(&redirect->expire_endpoints, &endpoint->expire_node);
    }

    endpoint->bound = TRUE;
    endpoint->origin = origin;

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

/* The closed socket's endpoint, bound or expiring: its handle may be reused by another socket */
static void fort_redirect_endpoint_close(PFORT_REDIRECT redirect, UINT64 endpoint_handle)
{
    /* Most sockets are closed while no endpoints */
    if ((redirect->endpoints_counts[0] | redirect->endpoints_counts[1]) == 0)
        return;

    KLOCK_QUEUE_HANDLE lock_queue;
    PFORT_REDIRECT_ENDPOINT endpoint =
            fort_redirect_endpoint_lock_find(redirect, endpoint_handle, &lock_queue);

    if (endpoint != NULL) {
        fort_redirect_endpoint_del(redirect, endpoint);
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

/* Not removed by the lookup: the connection may be authorized twice */
FORT_API BOOL fort_redirect_endpoint_origin(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_CONF_META_CONN conn,
        PFORT_FLOW_ORIGIN origin)
{
    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(inMetaValues);
    if (endpoint_handle == 0)
        return FALSE;

    KLOCK_QUEUE_HANDLE lock_queue;
    PCFORT_REDIRECT_ENDPOINT endpoint =
            fort_redirect_endpoint_lock_find(redirect, endpoint_handle, &lock_queue);

    const BOOL found = (endpoint != NULL && fort_redirect_endpoint_conn_equal(endpoint, conn));
    if (found) {
        *origin = endpoint->origin;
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

    const FORT_CALLOUT_ARG ca = {
        .inFixedValues = ra->inFixedValues,
        .inMetaValues = ra->inMetaValues,
        .isIPv6 = (UCHAR) conn->isIPv6,
    };

    fort_callout_fill_meta_ip(&ca, fi->localIp, &conn->local_ip);
    fort_callout_fill_meta_ip(&ca, fi->remoteIp, &conn->remote_ip);

    const UINT32 classify_flags = values[fi->flags].value.uint32;

    conn->is_loopback = (UINT16) fort_callout_redir_is_loopback(conn, classify_flags);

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

    const FORT_APP_DATA app_data = fort_callout_ale_conf_path_app_data(conn, appId, conf_ref);

    return (UCHAR) app_data.flags.proxy_id;
}

static void fort_callout_redir_set_relay_address(
        SOCKADDR_STORAGE *address, BOOL isIPv6, UINT16 relay_port)
{
    const USHORT port = RtlUshortByteSwap(relay_port);

    ip_addr_t ip;
    fort_redirect_relay_ip(isIPv6, &ip);

    if (isIPv6) {
        SOCKADDR_IN6 *sa = (SOCKADDR_IN6 *) address;
        RtlCopyMemory(&sa->sin6_addr, ip.v6.data, sizeof(sa->sin6_addr));
        sa->sin6_port = port;
    } else {
        SOCKADDR_IN *sa = (SOCKADDR_IN *) address;
        sa->sin_addr.s_addr = RtlUlongByteSwap(ip.v4);
        sa->sin_port = port;
    }
}

/* The context is freed by WFP */
static NTSTATUS fort_callout_redir_request(PCFORT_REDIRECT_ARG ra, UINT64 classifyHandle,
        PCFORT_PROXY_REDIRECT_CONTEXT ctx, UINT16 relay_port)
{
    FWPS_CONNECT_REQUEST0 *req = NULL;

    NTSTATUS status = FwpsAcquireWritableLayerDataPointer0(
            classifyHandle, ra->filter->filterId, 0, (PVOID *) &req, ra->classifyOut);
    if (!NT_SUCCESS(status))
        return status;

    PFORT_PROXY_REDIRECT_CONTEXT req_ctx =
            fort_mem_alloc(sizeof(FORT_PROXY_REDIRECT_CONTEXT), FORT_REDIRECT_POOL_TAG);

    if (req_ctx != NULL) {
        RtlCopyMemory(req_ctx, ctx, sizeof(FORT_PROXY_REDIRECT_CONTEXT));

        fort_callout_redir_set_relay_address(&req->remoteAddressAndPort, ctx->is_ipv6, relay_port);

        req->localRedirectTargetPID = fort_device()->client_process_id;
        req->localRedirectHandle = fort_device()->redirect.handle;
        req->localRedirectContext = req_ctx;
        req->localRedirectContextSize = sizeof(FORT_PROXY_REDIRECT_CONTEXT);
    } else {
        status = STATUS_INSUFFICIENT_RESOURCES;
    }

    FwpsApplyModifiedLayerData0(classifyHandle, req, 0);

    return status;
}

static NTSTATUS fort_callout_redir_apply(
        PCFORT_REDIRECT_ARG ra, PCFORT_PROXY_REDIRECT_CONTEXT ctx, UINT16 relay_port)
{
    UINT64 classifyHandle = 0;
    NTSTATUS status = FwpsAcquireClassifyHandle0((void *) ra->classifyContext, 0, &classifyHandle);
    if (!NT_SUCCESS(status))
        return status;

    status = fort_callout_redir_request(ra, classifyHandle, ctx, relay_port);

    FwpsReleaseClassifyHandle0(classifyHandle);

    if (NT_SUCCESS(status)) {
        FWPS_CLASSIFY_OUT0 *classifyOut = ra->classifyOut;
        classifyOut->actionType = FWP_ACTION_PERMIT;
        classifyOut->rights &= ~FWPS_RIGHT_ACTION_WRITE;
    }

    return status;
}

/* Redirect the connection to the master's proxy relay: a failed one is blocked by ALE auth */
static BOOL fort_callout_redir_connect(PCFORT_REDIRECT_ARG ra, PCFORT_CONF_META_CONN conn,
        FORT_REDIRECT_AUTH auth, UINT16 relay_port)
{
    FORT_PROXY_REDIRECT_CONTEXT ctx;
    RtlZeroMemory(&ctx, sizeof(ctx)); /* its padding is copied to the relay */

    ctx.is_ipv6 = (UCHAR) conn->isIPv6;
    ctx.proxy_id = conn->proxy_id;
    ctx.remote_port = conn->remote_port;
    ctx.process_id = conn->process_id;
    ctx.remote_ip = conn->remote_ip;

    const NTSTATUS status = fort_callout_redir_apply(ra, &ctx, relay_port);
    if (!NT_SUCCESS(status)) {
        LOG("Redirect: Error: %x\n", status);
        return FALSE;
    }

    /* ALE auth doesn't see the UDP connection's redirect state: its origin is known before */
    if (auth == FORT_REDIRECT_AUTH_ALE && conn->ip_proto == IpProto_UDP) {
        fort_redirect_endpoint_add(ra, conn, &ctx, relay_port);
    }

    return TRUE;
}

/* The first destination is asked, ignored or pended till the process's file check by ALE auth */
inline static BOOL fort_callout_redir_ale_decided(PCFORT_CONF_META_CONN conn)
{
    if (conn->file_unknown)
        return TRUE;

    return conn->ask_to_connect || conn->ignore;
}

/* The UDP socket's other destination is decided by its original remote here */
static FORT_REDIRECT_AUTH fort_callout_redir_auth(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    if (conn->ip_proto != IpProto_UDP)
        return FORT_REDIRECT_AUTH_ALE;

    const FORT_REDIRECT_DEST dest =
            fort_redirect_endpoint_dest(&fort_device()->redirect, ca->inMetaValues, conn);
    if (dest == FORT_REDIRECT_DEST_NONE)
        return FORT_REDIRECT_AUTH_BLOCKED;

    const BOOL other = (dest == FORT_REDIRECT_DEST_OTHER);

    conn->proxied = TRUE;

    fort_callout_ale_conn_decide(ca, conn, conf_ref, filter);

    if (!conn->act.blocked) {
        return other ? FORT_REDIRECT_AUTH_ALLOWED : FORT_REDIRECT_AUTH_ALE;
    }

    if (other)
        return FORT_REDIRECT_AUTH_BLOCKED;

    const BOOL asked = fort_callout_redir_ale_decided(conn);

    return asked ? FORT_REDIRECT_AUTH_ALE : FORT_REDIRECT_AUTH_BLOCKED;
}

/* The allowed other destination has no ALE auth to log it */
static void fort_callout_redir_log_conn(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    if (!fort_callout_ale_log_conn_check(ca, conn, conf_ref, conf_flags))
        return;

    FORT_IRP_INFO irp_info = { 0 };

    fort_buffer_conn_write(&fort_device()->buffer, conn, &irp_info, FORT_BUFFER_CONN_WRITE_CONN);

    fort_buffer_irp_complete(&irp_info, STATUS_SUCCESS);
}

static void fort_callout_redir_check_conf(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    const FORT_CONF_CONN_FILTER filter = fort_callout_ale_conn_filter(conf_ref, conf_flags);

    if (!fort_conf_conn_proxy_relayed(&filter, conn))
        return; /* no proxy takes it: without the App's lookup */

    const UCHAR proxy_id = fort_callout_redir_app_proxy_id(ra, conn, conf_ref);

    if (fort_conf_conn_proxy_zoned(&filter, proxy_id)) {
        conn->host_zones_mask = fort_host_ips_zones_mask(&fort_device()->host_ips, conn);
    }

    const UINT16 relay_port = fort_conf_conn_proxy_relay_port(&filter, conn, proxy_id);
    if (relay_port == 0)
        return;

    conn->proxy_id = proxy_id; /* of the connection redirected as proxied */

    /* The App's data is found by fort_callout_redir_app_proxy_id() already: no process path */
    const FORT_CALLOUT_ARG ca = { .inMetaValues = ra->inMetaValues };

    const FORT_REDIRECT_AUTH auth = fort_callout_redir_auth(&ca, conn, conf_ref, &filter);
    if (auth == FORT_REDIRECT_AUTH_BLOCKED)
        return; /* blocked by its ALE auth */

    if (!fort_callout_redir_connect(ra, conn, auth, relay_port))
        return;

    if (auth == FORT_REDIRECT_AUTH_ALLOWED) {
        fort_callout_redir_log_conn(&ca, conn, conf_ref, conf_flags);
    }
}

static void fort_callout_redir_by_conf(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(device_conf);
    if (!fort_conf_conn_proxy_redirectable(conn, conf_flags))
        return;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    if (conf_ref->conf.proxy_apps) {
        fort_callout_redir_check_conf(ra, conn, conf_ref, conf_flags);
    }

    fort_conf_ref_put(device_conf, conf_ref);
}

static UCHAR fort_callout_redir_proc_conf_proxy_id(
        PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    if (!conf_ref->conf.proxy_apps)
        return 0;

    const FORT_CONF_CONN_FILTER filter = fort_callout_ale_conn_filter(conf_ref, conf_flags);

    /* The path is of the process's image name */
    const FORT_APP_DATA app_data =
            fort_callout_ale_conf_path_app_data(conn, /*metaPath=*/NULL, conf_ref);

    return fort_conf_conn_net_proxy_id(&filter, conn, app_data);
}

FORT_API UCHAR fort_callout_redir_proc_proxy_id(PCFORT_PROC_PROXY proc_proxy)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(device_conf);
    if (!conf_flags.proxy_enabled)
        return 0;

    FORT_CONF_META_CONN conn = {
        .isIPv6 = proc_proxy->isIPv6,
        .is_loopback = proc_proxy->is_loopback,
        .ip_proto = IpProto_TCP,
        .remote_port = proc_proxy->remote_port,
        .remote_ip = proc_proxy->remote_ip,
    };

    fort_callout_ale_set_conn_proc(&conn, proc_proxy->process_id);

    conn.image_name = fort_pstree_get_proc_image_name(&fort_device()->ps_tree, conn.process_id);
    if (conn.image_name == NULL)
        return 0; /* exited or the System's */

    UCHAR proxy_id = 0;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref != NULL) {
        proxy_id = fort_callout_redir_proc_conf_proxy_id(&conn, conf_ref, conf_flags);

        fort_conf_ref_put(device_conf, conf_ref);
    }

    fort_callout_ale_conn_free(&conn);

    return proxy_id;
}

inline static BOOL fort_callout_redir_proc_file_needed(
        PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref)
{
    /* Found as by the process's connection */
    const FORT_APP_DATA app_data =
            fort_callout_ale_conf_path_app_data(conn, /*metaPath=*/NULL, conf_ref);

    if (!conn->file_unknown || app_data.flags.found)
        return FALSE;

    return fort_conf_app_publisher_proxied(&conf_ref->conf, &conn->path);
}

static void fort_callout_redir_proc_conf_file_request(UINT32 process_id, PFORT_CONF_REF conf_ref)
{
    FORT_CONF_META_CONN conn = { 0 };

    fort_callout_ale_set_conn_proc(&conn, process_id);

    conn.image_name = fort_pstree_get_proc_image_name(&fort_device()->ps_tree, process_id);
    if (conn.image_name == NULL)
        return;

    if (fort_callout_redir_proc_file_needed(&conn, conf_ref)) {
        FORT_IRP_INFO irp_info = { .irp = NULL };

        /* On error it's requested again by the process's first connection */
        fort_callout_ale_file_request(&conn, &irp_info, /*recheck=*/FALSE);

        fort_buffer_irp_complete(&irp_info, STATUS_SUCCESS);
    }

    fort_callout_ale_conn_free(&conn);
}

FORT_API void fort_callout_redir_proc_file_request(UINT32 process_id)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    if (!fort_device_conf_flags(device_conf).proxy_enabled)
        return;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    /* Only a publisher's mask with a proxy needs the process's file */
    if (conf_ref->conf.proxy_apps && conf_ref->conf.publisher_apps_n != 0) {
        fort_callout_redir_proc_conf_file_request(process_id, conf_ref);
    }

    fort_conf_ref_put(device_conf, conf_ref);
}

/* The relay's connection with the redirected connection's records */
inline static void fort_callout_redir_redirected(
        PCFORT_REDIRECT_ARG ra, PCFORT_CONF_META_CONN conn, PCFORT_PROXY_REDIRECT_CONTEXT ctx)
{
    if (ctx == NULL || !conn->is_fort_service)
        return;

    fort_redirect_endpoint_add(ra, conn, ctx, /*relay_port=*/0);
}

static void fort_callout_redir_check(PCFORT_REDIRECT_ARG ra, PFORT_CONF_META_CONN conn)
{
    PFORT_REDIRECT redirect = &fort_device()->redirect;

    PCFORT_PROXY_REDIRECT_CONTEXT ctx;
    const FWPS_CONNECTION_REDIRECT_STATE state =
            fort_redirect_state(redirect, ra->inMetaValues, &ctx);

    if (state != FWPS_CONNECTION_NOT_REDIRECTED) {
        /* Redirected already: by the relay, or by another redirector (blocked by ALE auth) */
        fort_callout_redir_redirected(ra, conn, ctx);
        return;
    }

    if ((ra->classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) == 0)
        return;

    fort_callout_redir_by_conf(ra, conn);
}

// @CodeScene(disable:"Excess Number of Function Arguments")
static void NTAPI fort_callout_redir_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, void *layerData,
        const void *classifyContext, const FWPS_FILTER1 *filter, UINT64 flowContext,
        FWPS_CLASSIFY_OUT0 *classifyOut)
{
    FORT_CHECK_STACK(FORT_CALLOUT_REDIR_CLASSIFY);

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

// @CodeScene(disable:"Excess Number of Function Arguments")
static void NTAPI fort_callout_redir_closure_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, void *layerData,
        const void *classifyContext, const FWPS_FILTER1 *filter, UINT64 flowContext,
        FWPS_CLASSIFY_OUT0 *classifyOut)
{
    FORT_CHECK_STACK(FORT_CALLOUT_REDIR_CLOSURE_CLASSIFY);

    UNUSED(inFixedValues);
    UNUSED(layerData);
    UNUSED(classifyContext);
    UNUSED(filter);
    UNUSED(flowContext);

    if ((classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) != 0) {
        fort_callout_classify_continue(classifyOut);
    }

    const UINT64 endpoint_handle = fort_redirect_endpoint_handle(inMetaValues);
    if (endpoint_handle == 0)
        return;

    fort_redirect_endpoint_close(&fort_device()->redirect, endpoint_handle);
}

static NTSTATUS NTAPI fort_callout_redir_notify(
        FWPS_CALLOUT_NOTIFY_TYPE notifyType, const GUID *filterKey, FWPS_FILTER1 *filter)
{
    UNUSED(notifyType);
    UNUSED(filterKey);
    UNUSED(filter);

    return STATUS_SUCCESS;
}

typedef struct fort_redirect_callout
{
    const GUID *key;
    FWPS_CALLOUT_CLASSIFY_FN1 classifyFn;
} FORT_REDIRECT_CALLOUT;

static const FORT_REDIRECT_CALLOUT g_redirCallouts[FORT_REDIRECT_CALLOUT_IDS_COUNT] = {
    [FORT_REDIRECT_CONNECT4_ID] = { &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V4,
            &fort_callout_redir_classify },
    [FORT_REDIRECT_CONNECT6_ID] = { &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V6,
            &fort_callout_redir_classify },
    [FORT_REDIRECT_CLOSURE4_ID] = { &FORT_GUID_CALLOUT_ENDPOINT_CLOSURE_V4,
            &fort_callout_redir_closure_classify },
    [FORT_REDIRECT_CLOSURE6_ID] = { &FORT_GUID_CALLOUT_ENDPOINT_CLOSURE_V6,
            &fort_callout_redir_closure_classify },
};

static NTSTATUS fort_callout_redir_register(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    for (int i = 0; i < FORT_REDIRECT_CALLOUT_IDS_COUNT; ++i) {
        const FWPS_CALLOUT1 callout = {
            .calloutKey = *g_redirCallouts[i].key,
            .classifyFn = g_redirCallouts[i].classifyFn,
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

FORT_API void fort_redirect_open(PFORT_REDIRECT redirect)
{
    tommy_list_init(&redirect->free_endpoints);
    tommy_list_init(&redirect->expire_endpoints);

    tommy_arrayof_init(&redirect->endpoints, sizeof(FORT_REDIRECT_ENDPOINT));
    tommy_hashdyn_init(&redirect->endpoints_map);

    RtlZeroMemory(redirect->endpoints_counts, sizeof(redirect->endpoints_counts));

    KeInitializeSpinLock(&redirect->lock);
}

FORT_API void fort_redirect_close(PFORT_REDIRECT redirect)
{
    tommy_arrayof_done(&redirect->endpoints);
    tommy_hashdyn_done(&redirect->endpoints_map);
}

static NTSTATUS fort_callout_redir_create(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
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

FORT_API void fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    /* On an error the driver works without the redirect: its filters permit the connections of
     * the unregistered callouts, ALE auth blocks the proxied programs' ones */
    if (!NT_SUCCESS(fort_callout_redir_create(redirect, device))) {
        fort_callout_redir_remove(redirect);
    }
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
