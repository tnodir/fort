/* Fort Firewall Interface Binding Callouts */

#include "fortcout_bind.h"

#include "common/fortconf_bind.h"
#include "common/fortguid.h"

#include "fortcnf.h"
#include "fortcnf_conf.h"
#include "fortcout.h"
#include "fortcout_ale.h"
#include "fortcout_redir.h"
#include "fortcoutarg.h"
#include "fortdbg.h"
#include "fortdev.h"
#include "fortutl.h"

/* TCP is bound by its connect: the remote is known, so the loopback and the listeners are kept.
 * The changed local address of UDP has no effect there: it's bound by its socket's bind, so its
 * loopback and LAN are bound too. */
typedef struct fort_bind_layer
{
    UCHAR isIPv6 : 1;
    UCHAR connect : 1; /* has the remote address */

    UCHAR ip_proto; /* bound by the layer */

    UCHAR ipProtoIndex;
    UCHAR localIpIndex;
    UCHAR remoteIpIndex;
    UCHAR flagsIndex;
    UCHAR appIdIndex;
} FORT_BIND_LAYER, *PFORT_BIND_LAYER;

typedef const FORT_BIND_LAYER *PCFORT_BIND_LAYER;

static const FORT_BIND_LAYER g_bindUdp4 = {
    .ip_proto = IpProto_UDP,
    .ipProtoIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V4_IP_PROTOCOL,
    .localIpIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V4_IP_LOCAL_ADDRESS,
    .appIdIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V4_ALE_APP_ID,
};

static const FORT_BIND_LAYER g_bindUdp6 = {
    .isIPv6 = TRUE,
    .ip_proto = IpProto_UDP,
    .ipProtoIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V6_IP_PROTOCOL,
    .localIpIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V6_IP_LOCAL_ADDRESS,
    .appIdIndex = FWPS_FIELD_ALE_BIND_REDIRECT_V6_ALE_APP_ID,
};

static const FORT_BIND_LAYER g_bindTcp4 = {
    .connect = TRUE,
    .ip_proto = IpProto_TCP,
    .ipProtoIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_PROTOCOL,
    .localIpIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_LOCAL_ADDRESS,
    .remoteIpIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_IP_REMOTE_ADDRESS,
    .flagsIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_FLAGS,
    .appIdIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V4_ALE_APP_ID,
};

static const FORT_BIND_LAYER g_bindTcp6 = {
    .isIPv6 = TRUE,
    .connect = TRUE,
    .ip_proto = IpProto_TCP,
    .ipProtoIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_PROTOCOL,
    .localIpIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_LOCAL_ADDRESS,
    .remoteIpIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_IP_REMOTE_ADDRESS,
    .flagsIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_FLAGS,
    .appIdIndex = FWPS_FIELD_ALE_CONNECT_REDIRECT_V6_ALE_APP_ID,
};

inline static PCFORT_BIND_LAYER fort_callout_bind_layer(UINT16 layerId)
{
    switch (layerId) {
    case FWPS_LAYER_ALE_BIND_REDIRECT_V4:
        return &g_bindUdp4;
    case FWPS_LAYER_ALE_BIND_REDIRECT_V6:
        return &g_bindUdp6;
    case FWPS_LAYER_ALE_CONNECT_REDIRECT_V4:
        return &g_bindTcp4;
    default:
        return &g_bindTcp6;
    }
}

typedef struct fort_bind_arg
{
    const FWPS_INCOMING_VALUES0 *inFixedValues;
    const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues;
    const void *classifyContext;
    const FWPS_FILTER1 *filter;
    FWPS_CLASSIFY_OUT0 *classifyOut;
    PCFORT_BIND_LAYER layer;
} FORT_BIND_ARG, *PFORT_BIND_ARG;

typedef const FORT_BIND_ARG *PCFORT_BIND_ARG;

inline static BOOL fort_callout_bind_local_loopback(PCFORT_CONF_META_CONN conn)
{
    if (conn->isIPv6)
        return IN6_IS_ADDR_LOOPBACK((const IN6_ADDR *) conn->local_ip.v6.data);

    return (conn->local_ip.v4 >> 24) == 127;
}

inline static BOOL fort_callout_bind_loopback(PCFORT_BIND_ARG ba, PCFORT_CONF_META_CONN conn)
{
    PCFORT_BIND_LAYER layer = ba->layer;

    if (!layer->connect) {
        return fort_callout_bind_local_loopback(conn);
    }

    const UINT32 classify_flags = ba->inFixedValues->incomingValue[layer->flagsIndex].value.uint32;

    return fort_callout_ale_remote_loopback(conn, classify_flags);
}

static void fort_callout_bind_fill_conn(PCFORT_BIND_ARG ba, PFORT_CONF_META_CONN conn)
{
    PCFORT_BIND_LAYER layer = ba->layer;

    const FORT_CALLOUT_ARG ca = {
        .inFixedValues = ba->inFixedValues,
        .inMetaValues = ba->inMetaValues,
        .isIPv6 = layer->isIPv6,
    };

    fort_callout_fill_meta_ip(&ca, layer->localIpIndex, &conn->local_ip);

    if (layer->connect) {
        fort_callout_fill_meta_ip(&ca, layer->remoteIpIndex, &conn->remote_ip);
    }

    fort_ip6_unmap_conn(conn, layer->connect ? &conn->remote_ip : &conn->local_ip);

    conn->is_loopback = (UINT16) fort_callout_bind_loopback(ba, conn);

    fort_callout_ale_fill_meta_conn_proc(&ca, conn);
}

static void fort_callout_bind_set_address(SOCKADDR_STORAGE *address, BOOL isIPv6, ip_addr_t ip)
{
    fort_callout_set_address_ip(address, isIPv6, &ip);

    if (isIPv6) {
        SOCKADDR_IN6 *sa = (SOCKADDR_IN6 *) address;
        sa->sin6_family = AF_INET6; /* Windows 7: not set for TCP, the address is ignored then */
        sa->sin6_scope_id = 0; /* of the global address */
    }
}

static NTSTATUS fort_callout_bind_request(PCFORT_BIND_ARG ba, UINT64 classifyHandle, ip_addr_t ip)
{
    PVOID req = NULL;

    const NTSTATUS status = FwpsAcquireWritableLayerDataPointer0(
            classifyHandle, ba->filter->filterId, 0, &req, ba->classifyOut);
    if (!NT_SUCCESS(status))
        return status;

    SOCKADDR_STORAGE *address = ba->layer->connect
            ? &((FWPS_CONNECT_REQUEST0 *) req)->localAddressAndPort
            : &((FWPS_BIND_REQUEST0 *) req)->localAddressAndPort;

    fort_callout_bind_set_address(address, ba->layer->isIPv6, ip);

    FwpsApplyModifiedLayerData0(classifyHandle, req, 0);

    return STATUS_SUCCESS;
}

/* On an error the socket stays unbound: ALE auth blocks its connections */
static void fort_callout_bind_apply(PCFORT_BIND_ARG ba, ip_addr_t ip)
{
    UINT64 classifyHandle = 0;
    NTSTATUS status = FwpsAcquireClassifyHandle0((void *) ba->classifyContext, 0, &classifyHandle);

    if (NT_SUCCESS(status)) {
        status = fort_callout_bind_request(ba, classifyHandle, ip);

        FwpsReleaseClassifyHandle0(classifyHandle);
    }

    if (!NT_SUCCESS(status)) {
        LOG("Bind: Error: %x\n", status);
        return;
    }

    fort_callout_classify_permit_hard(ba->classifyOut);
}

/* TRUE, when the App's Bind can't matter: its search by the path is skipped */
inline static BOOL fort_callout_bind_skipped(
        PCFORT_BIND_ARG ba, PFORT_CONF_META_CONN conn, PCFORT_CONF_CONN_FILTER filter)
{
    if (!ba->layer->connect) {
        return filter->conf->binds.udp_mask == 0;
    }

    fort_conf_conn_set_local_net(filter, conn);

    return conn->is_local_net;
}

inline static BOOL fort_callout_bind_udp6_any(PCFORT_CONF_META_CONN conn)
{
    if (conn->ip_proto != IpProto_UDP || !conn->isIPv6)
        return FALSE;

    return IN6_IS_ADDR_UNSPECIFIED((const IN6_ADDR *) conn->local_ip.v6.data);
}

/* A dual-stack UDP socket goes by IPv4, when the interface has no IPv6. An IPv6-only one can't be
 * told from it here: its bind fails then. */
static BOOL fort_callout_bind_conn_ip(PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn,
        const FORT_APP_DATA app_data, ip_addr_t *ip)
{
    if (fort_conf_conn_bind_ip(filter, conn, app_data, ip))
        return TRUE;

    if (!fort_callout_bind_udp6_any(conn))
        return FALSE;

    conn->isIPv6 = FALSE; /* its unspecified local address is the same */

    return fort_conf_conn_bind_ip(filter, conn, app_data, ip);
}

static void fort_callout_bind_check_conf(PCFORT_BIND_ARG ba, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    const FORT_CONF_CONN_FILTER filter = fort_callout_ale_conn_filter(conf_ref, conf_flags);

    if (fort_callout_bind_skipped(ba, conn, &filter))
        return;

    const FWP_BYTE_BLOB *appId = fort_callout_ale_app_id(ba->inFixedValues, ba->layer->appIdIndex);
    if (appId == NULL)
        return;

    const FORT_APP_DATA app_data = fort_callout_ale_conf_path_app_data(conn, appId, conf_ref);

    ip_addr_t ip;
    if (!fort_callout_bind_conn_ip(&filter, conn, app_data, &ip))
        return; /* blocked by ALE auth, when the interface has no address */

    if (fort_conf_conn_local_ip_equal(conn, &ip))
        return;

    if (ba->layer->isIPv6 && !conn->isIPv6) {
        ip.v6 = fort_ip4_mapped_ip6(ip.v4);
    }

    fort_callout_bind_apply(ba, ip);
}

static void fort_callout_bind_by_conf(PCFORT_BIND_ARG ba, PFORT_CONF_META_CONN conn)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    if (conf_ref->conf.bind_apps) {
        fort_callout_bind_check_conf(ba, conn, conf_ref, fort_device_conf_flags(device_conf));
    }

    fort_conf_ref_put(device_conf, conf_ref);
}

// @CodeScene(disable:"Excess Number of Function Arguments")
static void NTAPI fort_callout_bind_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, void *layerData,
        const void *classifyContext, const FWPS_FILTER1 *filter, UINT64 flowContext,
        FWPS_CLASSIFY_OUT0 *classifyOut)
{
    FORT_CHECK_STACK(FORT_CALLOUT_BIND_CLASSIFY);

    UNUSED(layerData);
    UNUSED(flowContext);

    if ((classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) == 0)
        return;

    fort_callout_classify_continue(classifyOut);

    PCFORT_BIND_LAYER layer = fort_callout_bind_layer(inFixedValues->layerId);

    if (inFixedValues->incomingValue[layer->ipProtoIndex].value.uint8 != layer->ip_proto)
        return;

    const FORT_BIND_ARG ba = {
        .inFixedValues = inFixedValues,
        .inMetaValues = inMetaValues,
        .classifyContext = classifyContext,
        .filter = filter,
        .classifyOut = classifyOut,
        .layer = layer,
    };

    FORT_CONF_META_CONN conn = {
        .isIPv6 = layer->isIPv6,
        .flow_ip6 = layer->isIPv6,
        .ip_proto = layer->ip_proto,
    };

    fort_callout_bind_fill_conn(&ba, &conn);

    if (!conn.is_loopback) {
        fort_callout_bind_by_conf(&ba, &conn);
    }

    fort_callout_ale_conn_free(&conn);
}

static const FORT_REDIRECT_CALLOUT g_bindCallouts[FORT_BIND_CALLOUT_IDS_COUNT] = {
    [FORT_BIND_UDP4_ID] = { &FORT_GUID_CALLOUT_BIND_UDP_V4, &fort_callout_bind_classify },
    [FORT_BIND_UDP6_ID] = { &FORT_GUID_CALLOUT_BIND_UDP_V6, &fort_callout_bind_classify },
    [FORT_BIND_TCP4_ID] = { &FORT_GUID_CALLOUT_BIND_TCP_V4, &fort_callout_bind_classify },
    [FORT_BIND_TCP6_ID] = { &FORT_GUID_CALLOUT_BIND_TCP_V6, &fort_callout_bind_classify },
};

FORT_API void fort_callout_bind_install(PFORT_BIND bind, PDEVICE_OBJECT device)
{
    /* The indexes after the redirect callouts' and its handle's */
    const UINT32 index = FORT_STAT_CALLOUT_IDS_COUNT + FORT_REDIRECT_CALLOUT_IDS_COUNT + 1;

    for (int i = 0; i < FORT_BIND_CALLOUT_IDS_COUNT; ++i) {
        const NTSTATUS status = fort_callout_register_redirect(
                device, &g_bindCallouts[i], &bind->callout_ids[i], index + i);

        /* On an error ALE auth blocks the not bound connections */
        if (!NT_SUCCESS(status)) {
            fort_callout_bind_remove(bind);
            return;
        }
    }
}

FORT_API void fort_callout_bind_remove(PFORT_BIND bind)
{
    for (int i = 0; i < FORT_BIND_CALLOUT_IDS_COUNT; ++i) {
        fort_callout_unregister(&bind->callout_ids[i]);
    }
}
