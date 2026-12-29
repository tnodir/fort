/* Fort Firewall Driver Configuration: Connection's Proxy */

#include "fortconf_proxy.h"

#include "fortcmnutl.h"
#include "fortconf_app.h"
#include "fortdef.h"

/* The DNS Client service */
#define FORT_DNSCACHE_PATH      FORT_SVCHOST_PREFIX L"dnscache"
#define FORT_DNSCACHE_PATH_SIZE (sizeof(FORT_DNSCACHE_PATH) - sizeof(WCHAR))

FORT_API BOOL fort_conf_conn_is_relay_accept(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_RELAY_PORTS relay_ports)
{
    if (!conn->inbound || !conn->is_fort_service)
        return FALSE;

    const UINT16 relay_port = fort_conf_relay_port(relay_ports, conn);

    return relay_port != 0 && conn->local_port == relay_port;
}

/* The proxies_mask: of the App's proxy, or of all the proxies before the App's lookup */
#define FORT_CONF_PROXIES_MASK_ALL 0xFFFFFFFF

/* The proxy takes the outbound connection to another computer only */
inline static BOOL fort_conf_conn_proxy_outbound(PCFORT_CONF_META_CONN conn)
{
    return !conn->inbound && !conn->is_loopback;
}

inline static BOOL fort_conf_conn_proxy_skipped_net(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, UINT32 proxies_mask)
{
    if (!fort_conf_conn_proxy_outbound(conn))
        return TRUE;

    return conn->is_local_net && (filter->conf->proxies.locals_mask & proxies_mask) == 0;
}

/* The proxy's Zones: only to the accepted ones, not to the rejected ones */
inline static BOOL fort_conf_conn_proxy_skipped_zones(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, UCHAR proxy_id)
{
    if (!fort_conf_conn_proxy_zoned(filter, proxy_id))
        return FALSE;

    FORT_CONF_ZONES_CONN_FILTERED_OPT opt = {
        .rule_zones = filter->conf->proxies.zones[proxy_id - 1],
    };

    return filter->funcs->zones_conn_filtered(filter->ctx, conn, &opt)
            && fort_conf_zones_conn_rejected(&opt);
}

inline static BOOL fort_conf_conn_is_dns_client(PCFORT_CONF_META_CONN conn)
{
    return conn->real_path.len == FORT_DNSCACHE_PATH_SIZE
            && fort_mem_eql(conn->real_path.buffer, FORT_DNSCACHE_PATH, FORT_DNSCACHE_PATH_SIZE);
}

/* The DNS Client drops the replies from the relay's address: its UDP queries go directly, unless
 * its proxy is selected */
inline static BOOL fort_conf_conn_proxy_skipped_dns(
        PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (conn->ip_proto != IpProto_UDP || conn->remote_port != FORT_CONF_DNS_PORT)
        return FALSE;

    return app_data.flags.proxy_unset && fort_conf_conn_is_dns_client(conn);
}

/* The App's proxy skips the connection by its network, as the DNS Client's, then by its Zones */
inline static BOOL fort_conf_conn_proxy_skipped(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    const UCHAR proxy_id = app_data.proxy_id;

    return fort_conf_conn_proxy_skipped_net(filter, conn, fort_conf_proxy_id_mask(proxy_id))
            || fort_conf_conn_proxy_skipped_dns(conn, app_data)
            || fort_conf_conn_proxy_skipped_zones(filter, conn, proxy_id);
}

/* QUIC drops the replies from the relay's address: blocked, it falls back to TCP */
inline static BOOL fort_conf_conn_proxy_udp(
        PCFORT_CONF_PROXIES proxies, PCFORT_CONF_META_CONN conn, UINT32 proxies_mask)
{
    return conn->remote_port != FORT_CONF_HTTPS_PORT && (proxies->udp_mask & proxies_mask) != 0;
}

/* The proxy without IPv6 blocks it: the program falls back to IPv4 */
inline static BOOL fort_conf_conn_proxy_ipv6(
        PCFORT_CONF_PROXIES proxies, PCFORT_CONF_META_CONN conn, UINT32 proxies_mask)
{
    return !conn->isIPv6 || (proxies->ipv6_mask & proxies_mask) != 0;
}

/* The relay's port of the connection's protocol, before the check of its LAN address */
inline static UINT16 fort_conf_conn_proxy_port(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, UINT32 proxies_mask)
{
    if (proxies_mask == 0)
        return 0;

    PCFORT_CONF_PROXIES proxies = &filter->conf->proxies;

    if (conn->ip_proto == IpProto_UDP && !fort_conf_conn_proxy_udp(proxies, conn, proxies_mask))
        return 0; /* the proxy doesn't take the UDP: blocked by ALE auth */

    if (!fort_conf_conn_proxy_ipv6(proxies, conn, proxies_mask))
        return 0; /* the proxy doesn't take the IPv6: blocked by ALE auth */

    /* No relay: blocked by ALE auth */
    return fort_conf_relay_port(proxies->relay_ports, conn);
}

/* The App's proxy, none while the proxies are disabled or of the Service, which isn't redirected */
inline static UCHAR fort_conf_conn_app_proxy_id(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!filter->conf_flags.proxy_enabled || conn->is_fort_service)
        return 0;

    return app_data.proxy_id;
}

FORT_API BOOL fort_conf_conn_proxy_origin(PCFORT_CONF_META_CONN conn)
{
    return conn->proxied || conn->proxy_relay;
}

/* The relay doesn't know the connection's program or its original remote: blocked anyway */
inline static BOOL fort_conf_conn_proxy_broken(PCFORT_CONF_META_CONN conn)
{
    return conn->relay_unknown || conn->redirect_lost;
}

/* The proxied connection's App keeps its proxy, the App's other one is skipped by its proxy */
inline static BOOL fort_conf_conn_proxy_kept(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (fort_conf_conn_proxy_broken(conn))
        return FALSE;

    const UCHAR proxy_id = fort_conf_conn_app_proxy_id(filter, conn, app_data);

    if (fort_conf_conn_proxy_origin(conn)) {
        return proxy_id != 0 && proxy_id == conn->proxy_id;
    }

    if (proxy_id == 0 || fort_conf_conn_proxy_skipped(filter, conn, app_data))
        return TRUE;

    /* QUIC isn't proxied: the System's one to the DNS Forwarder's HTTP/3 servers is kept */
    return fort_conf_conn_dns_http3_allowed(filter, conn);
}

inline static UCHAR fort_conf_conn_proxy_blocked_reason(PCFORT_CONF_META_CONN conn)
{
    if (conn->relay_unknown)
        return FORT_CONN_REASON_PROXY_RELAY_UNKNOWN;

    if (conn->redirect_lost)
        return FORT_CONN_REASON_PROXY_REDIRECT_LOST;

    return FORT_CONN_REASON_PROXY_BLOCKED;
}

FORT_API BOOL fort_conf_conn_proxy_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    /* The not redirected outbound connection logs its App's proxy, which skips or blocks it */
    if (!fort_conf_conn_is_proxy(conn) && fort_conf_conn_proxy_outbound(conn)) {
        conn->proxy_id = fort_conf_conn_app_proxy_id(filter, conn, app_data);
    }

    if (!filter->conf_flags.filter_enabled || fort_conf_conn_proxy_kept(filter, conn, app_data))
        return FALSE;

    conn->act.blocked = TRUE;
    conn->act.permit_hard = FALSE;
    conn->reason = fort_conf_conn_proxy_blocked_reason(conn);
    return TRUE; /* block the not proxied connection */
}

FORT_API BOOL fort_conf_conn_redirect_lost_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    return conn->redirect_lost && fort_conf_conn_proxy_blocked(filter, conn, app_data);
}

FORT_API void fort_conf_conn_permit_proxy(PFORT_CONF_META_CONN conn)
{
    conn->act.blocked = FALSE;
    conn->act.permit_hard = TRUE;
    conn->reason = FORT_CONN_REASON_PROXY;
}

FORT_API BOOL fort_conf_conn_is_proxy(PCFORT_CONF_META_CONN conn)
{
    return fort_conf_conn_proxy_origin(conn) || fort_conf_conn_proxy_broken(conn);
}

FORT_API BOOL fort_conf_conn_lan_proxied(PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn)
{
    const FORT_CONF_FLAGS conf_flags = filter->conf_flags;

    if (!(conf_flags.filter_enabled && conf_flags.proxy_enabled))
        return FALSE;

    if (conn->act.blocked || conn->inbound)
        return FALSE;

    return conn->is_local_net && filter->conf->proxies.locals_mask != 0;
}

/* The program's connection: the relay's one follows it, the broken one is blocked anyway */
inline static BOOL fort_conf_conn_proxy_changeable(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (!(conf_flags.filter_enabled && conf_flags.proxy_enabled))
        return FALSE;

    if (conn->proxy_relay || fort_conf_conn_proxy_broken(conn))
        return FALSE;

    return fort_conf_conn_proxy_outbound(conn);
}

FORT_API BOOL fort_conf_conn_file_proxy_differs(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!conn->file_unknown || app_data.flags.found)
        return FALSE;

    if (!fort_conf_conn_proxy_changeable(conn, filter->conf_flags))
        return FALSE;

    /* Skipped by the unknown Apps' proxy */
    const BOOL direct = !conn->proxied && fort_conf_conn_proxy_kept(filter, conn, app_data);

    return fort_conf_app_publisher_proxy_differs(filter->conf, &conn->path, direct);
}

FORT_API BOOL fort_conf_conn_loopback_unfiltered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    const UCHAR proxy_id = fort_conf_conn_app_proxy_id(filter, conn, app_data);

    if ((filter->conf->proxies.loopback_mask & fort_conf_proxy_id_mask(proxy_id)) != 0)
        return FALSE; /* filtered by its App */

    conn->loopback_app_decided = FALSE;

    if (filter->conf_flags.filter_locals)
        return FALSE; /* filtered as the local address */

    return TRUE; /* allow the loopback */
}

FORT_API BOOL fort_conf_conn_relay_kept(PFORT_CONF_META_CONN conn)
{
    if (!conn->relay_reauth || conn->ignore)
        return FALSE;

    if (!conn->act.blocked)
        return FALSE;

    fort_conf_conn_permit_proxy(conn);
    return TRUE; /* permit the relay's flow till its close */
}

FORT_API BOOL fort_conf_conn_proxy_redirectable(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (!conf_flags.proxy_enabled)
        return FALSE;

    if (!fort_conf_conn_is_tcp_udp(conn))
        return FALSE;

    if (conn->is_loopback)
        return FALSE;

    return !conn->is_fort_service;
}

FORT_API BOOL fort_conf_conn_proxy_relayed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    if (fort_conf_conn_proxy_port(filter, conn, FORT_CONF_PROXIES_MASK_ALL) == 0)
        return FALSE;

    /* LAN addresses */
    fort_conf_conn_set_local_net(filter, conn);

    return !fort_conf_conn_proxy_skipped_net(filter, conn, FORT_CONF_PROXIES_MASK_ALL);
}

FORT_API UINT16 fort_conf_conn_proxy_relay_port(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    const UINT32 proxies_mask = fort_conf_proxy_id_mask(app_data.proxy_id);

    const UINT16 relay_port = fort_conf_conn_proxy_port(filter, conn, proxies_mask);
    if (relay_port == 0)
        return 0;

    /* The UDP socket keeps its first proxy till its closure: it waits for the file by ALE auth */
    if (conn->ip_proto == IpProto_UDP && fort_conf_conn_file_proxy_differs(filter, conn, app_data))
        return 0;

    return fort_conf_conn_proxy_skipped(filter, conn, app_data) ? 0 : relay_port;
}

FORT_API BOOL fort_conf_conn_lan_file_waited(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    /* The broken one is blocked anyway */
    if (!conn->file_unknown || fort_conf_conn_proxy_broken(conn))
        return FALSE;

    if (fort_conf_conn_file_proxy_differs(filter, conn, app_data))
        return TRUE;

    return fort_conf_conn_proxy_redirectable(conn, filter->conf_flags)
            && fort_conf_conn_proxy_relay_port(filter, conn, app_data) != 0;
}

FORT_API BOOL fort_conf_conn_proxy_zoned(PCFORT_CONF_CONN_FILTER filter, UCHAR proxy_id)
{
    return fort_conf_proxy_id_mask(proxy_id) != 0
            && !fort_conf_rule_zones_empty(filter->conf->proxies.zones[proxy_id - 1]);
}

FORT_API UCHAR fort_conf_conn_net_proxy_id(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!fort_conf_conn_proxy_redirectable(conn, filter->conf_flags))
        return 0;

    const UCHAR proxy_id = app_data.proxy_id;

    const UINT32 proxies_mask = fort_conf_proxy_id_mask(proxy_id);
    if (proxies_mask == 0)
        return 0;

    /* LAN addresses */
    fort_conf_conn_set_local_net(filter, conn);

    return fort_conf_conn_proxy_skipped_net(filter, conn, proxies_mask) ? 0 : proxy_id;
}
