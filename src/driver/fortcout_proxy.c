/* Fort Firewall Callouts: ALE: Proxy */

#include "fortcout_proxy.h"

#include "common/fortconf_proxy.h"

#include "fortcout_ale.h"
#include "fortcout_redir.h"
#include "fortdev.h"
#include "fortps.h"

/* The proxied or relay's flow keeps its origin, the decided proxied connection before its flow */
inline static BOOL fort_callout_proxy_reauth_origin(
        PFORT_CALLOUT_ALE_EXTRA cx, PFORT_FLOW_ORIGIN origin)
{
    if (!(fort_stat_has_proxy_flows(&fort_device()->stat)
                || fort_pending_has_decided_flows(&fort_device()->pending)))
        return FALSE;

    *origin = *fort_callout_ale_reauth_origin(cx);

    return fort_flow_origin_is_proxy(origin);
}

/* The redirected UDP connection has no redirect state to query: its reauthorization has the
 * redirected flag, its origin is in the endpoints' table */
static BOOL fort_callout_proxy_endpoint_origin(PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn,
        const FORT_CONF_FLAGS conf_flags, PFORT_FLOW_ORIGIN origin)
{
    PFORT_REDIRECT redirect = &fort_device()->redirect;

    if (!fort_redirect_endpoint_origin(redirect, ca->inMetaValues, conn, origin)
            || !origin->proxied)
        return FALSE;

    if ((fort_callout_ale_classify_flags(ca) & FWP_CONDITION_FLAG_IS_CONNECTION_REDIRECTED) != 0)
        return TRUE;

    /* Windows 10 loses the redirect records of the UDP socket's connect(): the relay gets its
     * datagrams without the original remote and drops them */
    origin->proxied = FALSE;
    origin->redirect_lost = TRUE;

    /* The disabled filter doesn't block it: it might be logged as an allowed direct connection */
    return conf_flags.filter_enabled;
}

/* The program's connection redirected to the master's proxy relay */
static BOOL fort_callout_proxy_proxied_origin(PCFORT_CALLOUT_ARG ca, PCFORT_CALLOUT_ALE_EXTRA cx,
        const FORT_CONF_FLAGS conf_flags, PFORT_FLOW_ORIGIN origin)
{
    PCFORT_CONF_META_CONN conn = &cx->conn;

    /* Redirected to the relay's port only: else no need to query the redirect state */
    if (conn->remote_port != fort_conf_relay_port(cx->relay_ports, conn))
        return FALSE;

    PFORT_REDIRECT redirect = &fort_device()->redirect;

    PCFORT_PROXY_REDIRECT_CONTEXT ctx;
    const FWPS_CONNECTION_REDIRECT_STATE state =
            fort_redirect_state(redirect, ca->inMetaValues, &ctx);

    if (state == FWPS_CONNECTION_REDIRECTED_BY_SELF && ctx != NULL) {
        fort_redirect_context_origin(ctx, /*relay=*/FALSE, origin);
        return TRUE;
    }

    return fort_callout_proxy_endpoint_origin(ca, conn, conf_flags, origin);
}

inline static BOOL fort_callout_proxy_is_proxy_conn(PCFORT_CALLOUT_ARG ca)
{
    return (fort_callout_ale_classify_flags(ca) & FWP_CONDITION_FLAG_IS_PROXY_CONNECTION) != 0;
}

inline static BOOL fort_callout_proxy_is_service_out(PCFORT_CONF_META_CONN conn)
{
    return !conn->inbound && conn->is_fort_service;
}

/* The relay's UDP connection has no proxy connection's flag */
inline static BOOL fort_callout_proxy_may_be_relay(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (!fort_callout_proxy_is_service_out(conn))
        return FALSE;

    return conn->ip_proto == IpProto_UDP || fort_callout_proxy_is_proxy_conn(ca);
}

/* The relay's connection by its endpoint: most of the Service's UDP is checked while none */
static BOOL fort_callout_proxy_relay_origin(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn, PFORT_FLOW_ORIGIN origin)
{
    PFORT_REDIRECT redirect = &fort_device()->redirect;

    if (!fort_redirect_has_endpoints(redirect, /*relay=*/TRUE))
        return FALSE;

    return fort_redirect_endpoint_origin(redirect, ca->inMetaValues, conn, origin)
            && origin->proxy_relay;
}

/* The Service's connection with the redirect records: of the relay */
inline static BOOL fort_callout_proxy_is_relay(PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    return fort_callout_proxy_is_service_out(conn) && fort_callout_proxy_is_proxy_conn(ca);
}

/* The proxied connection is to the loopback, the relay's one is the Service's proxy connection */
inline static BOOL fort_callout_proxy_side(PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    return conn->is_loopback || fort_callout_proxy_may_be_relay(ca, conn);
}

static BOOL fort_callout_proxy_origin(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        const FORT_CONF_FLAGS conf_flags, PFORT_FLOW_ORIGIN origin)
{
    PCFORT_CONF_META_CONN conn = &cx->conn;

    if (conn->inbound)
        return FALSE;

    /* Not by the flags: the flow outlives the proxy's disabling */
    if (conn->is_reauth && fort_callout_proxy_side(ca, conn)) {
        return fort_callout_proxy_reauth_origin(cx, origin);
    }

    if (!conf_flags.proxy_enabled)
        return FALSE;

    /* The Service isn't redirected: its endpoint in the table is of the relay's socket */
    if (fort_callout_proxy_may_be_relay(ca, conn)) {
        return fort_callout_proxy_relay_origin(ca, conn, origin);
    }

    /* Redirected to the loopback only */
    return conn->is_loopback && fort_callout_proxy_proxied_origin(ca, cx, conf_flags, origin);
}

static void fort_callout_proxy_set_relay(PFORT_CONF_META_CONN conn, UINT32 process_id)
{
    /* The reauthorization comes by the flow's kept origin only */
    conn->relay_reauth = conn->is_reauth;

    conn->image_name = fort_pstree_get_proc_image_name(&fort_device()->ps_tree, process_id);

    /* The System isn't in the processes' tree */
    if (conn->image_name == NULL && process_id != FORT_SYSTEM_PROCESS_ID) {
        conn->relay_unknown = TRUE;
        return; /* the client's process has exited */
    }

    conn->process_id = process_id;
    conn->is_fort_service = FALSE;
    conn->proxy_relay = TRUE;
}

/* The proxied or relay's connection is filtered by its original remote */
static void fort_callout_proxy_set_origin(PFORT_CONF_META_CONN conn, PCFORT_FLOW_ORIGIN origin)
{
    if (origin->proxy_relay) {
        fort_callout_proxy_set_relay(conn, origin->sender_process_id);
        if (!conn->proxy_relay)
            return;
    } else {
        conn->proxied = origin->proxied;
        conn->redirect_lost = origin->redirect_lost;
    }

    if (conn->isIPv6 != origin->remote_ip6) {
        conn->isIPv6 = origin->remote_ip6;
        /* Of another IP version */
        RtlZeroMemory(&conn->local_ip, sizeof(conn->local_ip));
    }

    conn->is_loopback = FALSE;
    conn->proxy_id = origin->remote.proxy_id;
    conn->remote_port = origin->remote.port;
    conn->remote_ip = origin->remote.ip;
}

FORT_API void fort_callout_proxy_fill_meta(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags)
{
    FORT_FLOW_ORIGIN origin;

    if (!fort_callout_proxy_origin(ca, cx, conf_flags, &origin)) {
        cx->conn.relay_unknown = (UINT16) fort_callout_proxy_is_relay(ca, &cx->conn);
        return;
    }

    fort_callout_proxy_set_origin(&cx->conn, &origin);

    /* The other destinations of the socket are decided at the redirect by its flow's origin */
    if (origin.proxied && cx->conn.ip_proto == IpProto_UDP) {
        const UINT64 endpoint_handle = fort_redirect_endpoint_handle(ca->inMetaValues);

        cx->endpoint_handle = (endpoint_handle != 0) ? endpoint_handle : cx->reauth_endpoint_handle;
    }
}

FORT_API BOOL fort_callout_proxy_lan_file_waited(
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_CONN_FILTER filter)
{
    if (conn->is_reauth || !fort_conf_conn_lan_proxied(filter, conn))
        return FALSE;

    return fort_conf_conn_lan_file_waited(filter, conn, conn->app.data);
}

FORT_API void fort_callout_proxy_check_lan(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    if (!fort_conf_conn_lan_proxied(filter, conn))
        return;

    const FORT_APP_DATA app_data = fort_callout_ale_conf_app_data(ca, conn, conf_ref);

    if (fort_callout_proxy_lan_file_waited(conn, filter))
        return; /* by fort_callout_ale_check_lan_file() */

    fort_conf_conn_proxy_blocked(filter, conn, app_data);
}
