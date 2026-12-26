/* Fort Firewall Driver Configuration: Connection's Bind to a Network Interface */

#include "fortconf_bind.h"

#include "fortcmnutl.h"
#include "fortdef.h"

/* Returns the App's Bind; 0: not bound, or the App has a proxy, which goes first */
inline static UCHAR fort_conf_app_bind_id(
        const FORT_CONF_FLAGS conf_flags, const FORT_APP_DATA app_data)
{
    if (conf_flags.proxy_enabled && app_data.proxy_id != 0)
        return 0;

    return app_data.bind_id;
}

/* TCP is bound always, UDP by its flag */
inline static BOOL fort_conf_bind_proto(PCFORT_CONF_BINDS binds, UCHAR bind_id, UCHAR ip_proto)
{
    if (ip_proto == IpProto_TCP)
        return TRUE;

    return ip_proto == IpProto_UDP && (binds->udp_mask & fort_conf_bind_id_mask(bind_id)) != 0;
}

/* Returns FALSE, when the interface has no address of the IP version */
inline static BOOL fort_conf_bind_ip(
        PCFORT_CONF_BINDS binds, UCHAR bind_id, BOOL isIPv6, ip_addr_t *ip)
{
    if (fort_conf_bind_id_mask(bind_id) == 0)
        return FALSE;

    if (isIPv6) {
        ip->v6 = binds->ip6[bind_id - 1];

        return ip->v6.lo64 != 0 || ip->v6.hi64 != 0;
    }

    ip->v4 = binds->ip4[bind_id - 1];

    return ip->v4 != 0;
}

FORT_API BOOL fort_conf_conn_local_ip_equal(PCFORT_CONF_META_CONN conn, const ip_addr_t *ip)
{
    if (conn->isIPv6)
        return fort_ip6_cmp(&conn->local_ip.v6, &ip->v6) == 0;

    return conn->local_ip.v4 == ip->v4;
}

inline static BOOL fort_conf_conn_bind_skipped(PCFORT_CONF_META_CONN conn)
{
    return conn->is_loopback || conn->is_local_net;
}

inline static BOOL fort_conf_conn_bound(
        PCFORT_CONF_BINDS binds, PCFORT_CONF_META_CONN conn, UCHAR bind_id)
{
    ip_addr_t ip;
    if (!fort_conf_bind_ip(binds, bind_id, conn->isIPv6, &ip))
        return FALSE;

    return fort_conf_conn_local_ip_equal(conn, &ip);
}

FORT_API BOOL fort_conf_conn_bind_ip(PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn,
        const FORT_APP_DATA app_data, ip_addr_t *ip)
{
    if (conn->inbound || fort_conf_conn_bind_skipped(conn))
        return FALSE;

    PCFORT_CONF_BINDS binds = &filter->conf->binds;

    const UCHAR bind_id = fort_conf_app_bind_id(filter->conf_flags, app_data);

    if (bind_id == 0 || !fort_conf_bind_proto(binds, bind_id, conn->ip_proto))
        return FALSE;

    return fort_conf_bind_ip(binds, bind_id, conn->isIPv6, ip);
}

FORT_API BOOL fort_conf_conn_bind_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!filter->conf_flags.filter_enabled || fort_conf_conn_bind_skipped(conn))
        return FALSE;

    const UCHAR bind_id = fort_conf_app_bind_id(filter->conf_flags, app_data);

    if (bind_id == 0 || fort_conf_conn_bound(&filter->conf->binds, conn, bind_id))
        return FALSE;

    conn->act.blocked = TRUE;
    conn->act.permit_hard = FALSE;
    conn->reason = FORT_CONN_REASON_BIND_BLOCKED;
    return TRUE; /* block the connection by another interface */
}
