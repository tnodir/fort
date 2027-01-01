/* Fort Firewall Driver Configuration: Connection's Filtering */

#include "fortconf_conn.h"

#include "fortconf_bind.h"
#include "fortconf_proxy.h"
#include "fortdef.h"

inline static BOOL fort_conf_conn_is_local_broadcast(PCFORT_CONF_META_CONN conn)
{
    if (conn->isIPv6) {
        return conn->remote_ip.v2 == 0x2FF;
    }

    return conn->remote_ip.v4 == 0xFFFFFFFF;
}

inline static BOOL fort_conf_conn_is_dns_query(PCFORT_CONF_META_CONN conn)
{
    return !conn->inbound && conn->remote_port == FORT_CONF_DNS_PORT;
}

/* The Service's DNS Forwarder listens on 127.0.0.1 and [::1] */
inline static BOOL fort_conf_conn_is_forwarder_ip(PCFORT_CONF_META_CONN conn)
{
    if (conn->isIPv6) {
        return conn->remote_ip.v6.lo64 == 0
                && conn->remote_ip.v6.hi64 == FORT_CONF_LOOPBACK_IP6_HI64;
    }

    return conn->remote_ip.v4 == FORT_CONF_LOOPBACK_IP4;
}

inline static BOOL fort_conf_conn_is_forwarder_query(PCFORT_CONF_META_CONN conn)
{
    return fort_conf_conn_is_dns_query(conn) && fort_conf_conn_is_forwarder_ip(conn);
}

/* The outbound loopback may be decided by its App, when its App's proxy filters it: checked
 * after the App's lookup */
inline static BOOL fort_conf_conn_loopback_app_decided(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags, BOOL filter_loopback)
{
    if (conn->inbound || !filter_loopback)
        return FALSE;

    return conf_flags.filter_enabled && conf_flags.proxy_enabled;
}

inline static BOOL fort_conf_conn_loopback_allowed(PFORT_CONF_META_CONN conn,
        const FORT_CONF_FLAGS conf_flags, const FORT_CONF_RELAY_PORTS relay_ports,
        BOOL filter_loopback)
{
    if (conf_flags.block_traffic)
        return FALSE;

    if (conf_flags.dns_forwarder_enabled && fort_conf_conn_is_forwarder_query(conn)) {
        /* The Service's DNS Forwarder asked by the loopback, even with the locals filtered */
        conn->act.permit_hard = TRUE;
        conn->reason = FORT_CONN_REASON_DNS_FORWARDER_QUERY;
        return TRUE;
    }

    if (conf_flags.proxy_enabled && fort_conf_conn_is_relay_accept(conn, relay_ports)) {
        conn->act.permit_hard = TRUE;
        return TRUE;
    }

    conn->loopback_app_decided =
            (UINT16) fort_conf_conn_loopback_app_decided(conn, conf_flags, filter_loopback);

    return !(conf_flags.filter_locals || conn->loopback_app_decided);
}

FORT_API BOOL fort_conf_conn_local_allowed(PFORT_CONF_META_CONN conn,
        const FORT_CONF_FLAGS conf_flags, const FORT_CONF_RELAY_PORTS relay_ports,
        BOOL filter_loopback)
{
    conn->is_broadcast = (UINT16) fort_conf_conn_is_local_broadcast(conn);

    /* Loopback */
    if (conn->is_loopback) {
        return fort_conf_conn_loopback_allowed(conn, conf_flags, relay_ports, filter_loopback);
    }

    if (conf_flags.filter_locals)
        return FALSE;

    /* Broadcast */
    if (conn->is_broadcast) {
        return !(conf_flags.block_traffic || conf_flags.block_lan_traffic);
    }

    return FALSE;
}

FORT_API BOOL fort_conf_conn_dns_query_logged(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (conn->reason != FORT_CONN_REASON_DNS_FORWARDER_QUERY)
        return FALSE;

    /* Without a flow context, the reauthorized one isn't known to be logged already */
    if (conn->is_reauth)
        return FALSE;

    return conf_flags.filter_enabled && conf_flags.log_dns_queries;
}

inline static BOOL fort_conf_conn_zone_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (fort_conf_rule_zones_empty(app_data.zones))
        return FALSE;

    FORT_CONF_ZONES_CONN_FILTERED_OPT opt = {
        .rule_zones = app_data.zones,
    };

    if (filter->funcs->zones_conn_filtered(filter->ctx, conn, &opt)) {
        if (opt.reject.included) {
            conn->act.zone_id = opt.reject.zone_id;
            conn->act.blocked = TRUE;
            return TRUE; /* block Rejected Zones */
        }

        if (opt.accept.filtered) {
            conn->act.zone_id = opt.accept.zone_id;
            conn->act.blocked = !opt.accept.included;
            return TRUE; /* allow/block-not Accepted Zones */
        }
    }

    return FALSE;
}

inline static BOOL fort_conf_conn_glob_rule_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, BOOL is_post, UCHAR reason)
{
    if (!filter->funcs->rules_glob_conn_filtered(filter->ctx, conn, is_post))
        return FALSE;

    conn->reason = reason;
    return TRUE;
}

inline static BOOL fort_conf_conn_app_rule_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    PCFORT_CONF_RULE rule = conn->app.rule;
    if (rule == NULL)
        return FALSE;

    if (!filter->funcs->app_rule_conn_filtered(filter->ctx, conn, rule))
        return FALSE;

    /* A Rule of the rule's set keeps its id */
    conn->reason = (conn->rule_id != 0) ? FORT_CONN_REASON_RULE : FORT_CONN_REASON_PROGRAM_FILTER;
    return TRUE;
}

inline static BOOL fort_conf_conn_app_direction_blocked(
        PFORT_CONF_META_CONN conn, const FORT_APP_FLAGS app_flags)
{
    if (conn->inbound) {
        if (!app_flags.block_inbound)
            return FALSE;

        conn->reason = FORT_CONN_REASON_BLOCK_INBOUND;
        return TRUE; /* block Inbound */
    }

    if (!app_flags.block_outbound)
        return FALSE;

    conn->reason = FORT_CONN_REASON_BLOCK_OUTBOUND;
    return TRUE; /* block Outbound */
}

inline static BOOL fort_conf_conn_app_net_blocked(
        PFORT_CONF_META_CONN conn, const FORT_APP_FLAGS app_flags)
{
    if (!conn->is_local_net) {
        if (!app_flags.block_inet)
            return FALSE;

        conn->reason = FORT_CONN_REASON_BLOCK_INET;
        return TRUE; /* block Internet */
    }

    if (!app_flags.block_lan || conn->is_loopback)
        return FALSE;

    conn->reason = FORT_CONN_REASON_BLOCK_LAN;
    return TRUE; /* block LAN */
}

inline static BOOL fort_conf_conn_app_flags_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (app_data.flags.blocked) {
        conn->reason = FORT_CONN_REASON_PROGRAM;
        return TRUE; /* block Program */
    }

    if (fort_conf_conn_app_direction_blocked(conn, app_data.flags))
        return TRUE;

    if (fort_conf_conn_app_net_blocked(conn, app_data.flags))
        return TRUE;

    if (filter->conf_flags.group_blocked
            && filter->funcs->groups_mask_blocked(filter->ctx, app_data.groups)) {
        conn->reason = FORT_CONN_REASON_GROUP;
        return TRUE; /* block Groups */
    }

    return FALSE;
}

inline static BOOL fort_conf_conn_groups_rule_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, UINT32 groups_mask)
{
    if (!filter->funcs->groups_rules_conn_filtered(filter->ctx, conn, groups_mask))
        return FALSE;

    conn->reason = FORT_CONN_REASON_RULE;
    return TRUE;
}

static BOOL fort_conf_conn_app_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (fort_conf_conn_app_flags_blocked(filter, conn, app_data)) {
        conn->act.blocked = TRUE;
        return TRUE; /* filtered by App Flags */
    }

    if (fort_conf_conn_zone_filtered(filter, conn, app_data)) {
        conn->reason = FORT_CONN_REASON_ZONE;
        return TRUE; /* filtered by Zones */
    }

    if (fort_conf_conn_groups_rule_filtered(filter, conn, app_data.groups))
        return TRUE; /* filtered by the Groups' Rules */

    /* The Program's Network Filters, then its Rules */
    return fort_conf_conn_app_rule_filtered(filter, conn);
}

inline static UCHAR fort_conf_conn_app_mismatch_reason(const FORT_APP_FLAGS app_flags)
{
    if (app_flags.publisher_mismatch != 0)
        return FORT_CONN_REASON_APP_PUBLISHER_MISMATCH;

    if (app_flags.file_changed != 0)
        return FORT_CONN_REASON_APP_FILE_CHANGED;

    if (app_flags.file_unverified != 0)
        return FORT_CONN_REASON_APP_FILE_UNVERIFIED;

    return 0;
}

/* The unknown App is asked only when it's logged, the Program's file mismatch always */
inline static BOOL fort_conf_conn_unknown_app_asked(
        const FORT_CONF_FLAGS conf_flags, const FORT_APP_FLAGS app_flags)
{
    return conf_flags.log_app || fort_conf_conn_app_mismatch_reason(app_flags) != 0;
}

FORT_API BOOL fort_conf_app_asked(const FORT_CONF_FLAGS conf_flags, const FORT_APP_DATA app_data)
{
    if (!conf_flags.ask_to_connect)
        return FALSE;

    return app_data.flags.found == 0 ? fort_conf_conn_unknown_app_asked(conf_flags, app_data.flags)
                                     : app_data.flags.alerted;
}

inline static BOOL fort_conf_conn_app_found(
        PCFORT_CONF_CONN_FILTER filter, const FORT_APP_DATA app_data)
{
    /* The alerted App is asked, as an unknown one */
    return app_data.flags.found != 0 && !fort_conf_app_asked(filter->conf_flags, app_data);
}

inline static void fort_conf_conn_app_filter(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (fort_conf_conn_glob_rule_filtered(
                filter, conn, /*is_post=*/FALSE, FORT_CONN_REASON_RULE_GLOB_PRE)) {
        return; /* filtered by Global Rule Pre Apps */
    }

    const BOOL app_found = fort_conf_conn_app_found(filter, app_data);
    if (app_found ? fort_conf_conn_app_filtered(filter, conn, app_data) : conn->act.blocked) {
        return; /* filtered by App or Filter Mode */
    }

    if (fort_conf_conn_glob_rule_filtered(
                filter, conn, /*is_post=*/TRUE, FORT_CONN_REASON_RULE_GLOB_POST)) {
        return; /* filtered by Global Rule Post Apps */
    }

    if (app_found) {
        conn->act.blocked = (UCHAR) app_data.flags.ask; /* allow or ask App */
        conn->act.ask = (UCHAR) app_data.flags.ask;
        conn->reason = FORT_CONN_REASON_PROGRAM;
    }
}

inline static BOOL fort_conf_conn_filter_mode_filtered(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    conn->reason = FORT_CONN_REASON_FILTER_MODE;

    /* Auto-Learn */
    if (conf_flags.allow_all_new) {
        conn->act.blocked = FALSE;
        return FALSE;
    }

    /* Ask to Connect: block till the user's decision */
    if (conf_flags.ask_to_connect) {
        conn->act.blocked = TRUE;
        return FALSE;
    }

    /* Block/Allow All */
    if (conf_flags.app_block_all || conf_flags.app_allow_all) {
        conn->act.blocked = (UCHAR) conf_flags.app_block_all;
        return FALSE;
    }

    /* Ignore */
    conn->act.blocked = TRUE;
    conn->ignore = TRUE;
    conn->app_ignored = TRUE;
    return TRUE;
}

inline static BOOL fort_conf_conn_unknown_app_filtered(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags, const FORT_APP_DATA app_data)
{
    /* Another publisher, a changed or unverified file of the Program's path: block or ask in any
     * Filter Mode */
    const UCHAR mismatch_reason = fort_conf_conn_app_mismatch_reason(app_data.flags);
    if (mismatch_reason != 0) {
        conn->act.blocked = TRUE;
        conn->reason = mismatch_reason;
        return FALSE;
    }

    return fort_conf_conn_filter_mode_filtered(conn, conf_flags);
}

/* Blocked by the Program's file mismatch, else by the Filter Mode */
inline static BOOL fort_conf_conn_unknown_app_blocked(
        PCFORT_CONF_META_CONN conn, const FORT_APP_FLAGS app_flags)
{
    const UCHAR mismatch_reason = fort_conf_conn_app_mismatch_reason(app_flags);

    return conn->reason == (mismatch_reason != 0 ? mismatch_reason : FORT_CONN_REASON_FILTER_MODE);
}

inline static BOOL fort_conf_conn_asked(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!conn->act.blocked)
        return FALSE;

    /* The not asked unknown App is blocked */
    if (app_data.flags.found == 0
            && !fort_conf_conn_unknown_app_asked(filter->conf_flags, app_data.flags))
        return FALSE;

    /* Asked by the App's, Rule's or Filter's action */
    if (conn->act.ask)
        return TRUE;

    /* Ask to Connect, when blocked by the Filter Mode or the file mismatch */
    return filter->conf_flags.ask_to_connect
            && fort_conf_conn_unknown_app_blocked(conn, app_data.flags);
}

/* Asked by the App's data, else by a Rule: decided by the user only */
inline static BOOL fort_conf_conn_asked_by_app(
        PCFORT_CONF_META_CONN conn, const FORT_APP_FLAGS app_flags)
{
    return conn->reason == FORT_CONN_REASON_PROGRAM
            || fort_conf_conn_unknown_app_blocked(conn, app_flags);
}

FORT_API BOOL fort_conf_conn_dns_http3_allowed(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn)
{
    if (conn->process_id != FORT_SYSTEM_PROCESS_ID || conn->inbound)
        return FALSE;

    if (conn->ip_proto != IpProto_UDP || conn->remote_port != FORT_CONF_HTTPS_PORT)
        return FALSE;

    PCFORT_CONF conf = filter->conf;
    PCFORT_CONF_ADDR_LIST addr_list =
            (PCFORT_CONF_ADDR_LIST) (conf->data + conf->dns_http3_addrs_off);

    return fort_conf_ip_inlist(addr_list, conn->remote_ip, conn->isIPv6);
}

inline static BOOL fort_conf_conn_fort_service_allowed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    const BOOL allowed = conn->is_fort_service ? filter->conf_flags.dns_forwarder_enabled
                                               : fort_conf_conn_dns_http3_allowed(filter, conn);
    if (!allowed)
        return FALSE;

    conn->act.blocked = FALSE;
    conn->act.permit_hard = TRUE;
    conn->reason = FORT_CONN_REASON_DNS_FORWARDER;
    return TRUE; /* allow Fort Firewall's DNS Forwarder */
}

inline static void fort_conf_conn_app_checked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!conn->act.blocked)
        return; /* collect traffic, when Filter Disabled or the address is allowed */

    if (fort_conf_conn_fort_service_allowed(filter, conn))
        return;

    const BOOL app_found = fort_conf_conn_app_found(filter, app_data);

    if (app_found || !fort_conf_conn_unknown_app_filtered(conn, filter->conf_flags, app_data)) {
        fort_conf_conn_app_filter(filter, conn, app_data);
    }

    const BOOL asked = fort_conf_conn_asked(filter, conn, app_data);

    conn->ask_to_connect = (UINT16) asked;
    conn->app_asked = (UINT16) (asked && fort_conf_conn_asked_by_app(conn, app_data.flags));
}

inline static void fort_conf_conn_unask(PFORT_CONF_META_CONN conn)
{
    conn->ask_to_connect = FALSE;
    conn->app_asked = FALSE;
}

/* The relay's allowed or asked one is permitted hard: its proxied connection is asked */
inline static void fort_conf_conn_relay_decided(PFORT_CONF_META_CONN conn)
{
    if (conn->act.blocked && !conn->ask_to_connect)
        return;

    fort_conf_conn_unask(conn);
    fort_conf_conn_permit_proxy(conn);
}

/* The connection doesn't go by its App's proxy or interface: blocks it */
inline static BOOL fort_conf_conn_route_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    return fort_conf_conn_proxy_blocked(filter, conn, app_data)
            || fort_conf_conn_bind_blocked(filter, conn, app_data);
}

/* The asked one, which doesn't go by its App's proxy or interface, is blocked whatever the user's
 * answer: it isn't asked */
inline static void fort_conf_conn_ask_route_checked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!conn->ask_to_connect || !fort_conf_conn_route_blocked(filter, conn, app_data))
        return;

    fort_conf_conn_unask(conn);
}

/* The Ignore mode's unknown App goes by its proxy too: its proxied or relay's connection is allowed
 * to keep the flow's origin, the one not going by the proxy is blocked */
inline static BOOL fort_conf_conn_ignored(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    if (!conn->ignore)
        return FALSE;

    const BOOL by_proxy = fort_conf_conn_proxy_origin(conn);

    if (!by_proxy && !fort_conf_conn_route_blocked(filter, conn, app_data))
        return TRUE;

    conn->ignore = FALSE;
    conn->act.blocked = (UCHAR) !by_proxy;
    return FALSE;
}

/* Allowed by the flags (Filter Disabled, the address allowed), else decided by the Program or waits
 * for the file, which may change its proxy */
inline static BOOL fort_conf_conn_flags_allowed(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    return !conn->act.blocked && !fort_conf_conn_file_proxy_differs(filter, conn, app_data);
}

FORT_API BOOL fort_conf_conn_app_allowed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    /* The relay's connection without its program isn't decided by the Service's rules */
    if (conn->relay_unknown && fort_conf_conn_proxy_blocked(filter, conn, app_data))
        return FALSE;

    const BOOL flags_allowed = fort_conf_conn_flags_allowed(filter, conn, app_data);

    fort_conf_conn_app_checked(filter, conn, app_data);

    if (fort_conf_conn_ignored(filter, conn, app_data))
        return FALSE;

    if (conn->proxy_relay) {
        fort_conf_conn_relay_decided(conn);
    }

    /* The asked one is pended at once, else it waits for the process's file check: the file may
     * change its Program */
    if (conn->file_unknown && !flags_allowed) {
        conn->act.blocked = TRUE;
    }

    /* The blocked or asked one keeps its reason */
    if (conn->act.blocked) {
        fort_conf_conn_ask_route_checked(filter, conn, app_data);
        return FALSE;
    }

    return !fort_conf_conn_route_blocked(filter, conn, app_data);
}

FORT_API BOOL fort_conf_conn_ask_allowed(PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn,
        const FORT_APP_DATA app_data, UCHAR reason)
{
    conn->act.blocked = FALSE;
    conn->reason = reason;

    return !fort_conf_conn_route_blocked(filter, conn, app_data);
}

inline static BOOL fort_conf_conn_lan_flags_filtered(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (conf_flags.block_lan_traffic && !conn->is_loopback) {
        return TRUE; /* block LAN */
    }

    if (!conf_flags.filter_local_net) {
        conn->act.blocked = FALSE;
        return TRUE; /* allow Local Network */
    }

    return FALSE;
}

inline static BOOL fort_conf_conn_inet_flags_filtered(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (conf_flags.block_inet_traffic && !conn->is_broadcast) {
        return TRUE; /* block Internet */
    }

    return FALSE;
}

inline static BOOL fort_conf_conn_net_flags_filtered(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (conn->is_local_net) {
        return fort_conf_conn_lan_flags_filtered(conn, conf_flags);
    } else {
        return fort_conf_conn_inet_flags_filtered(conn, conf_flags);
    }
}

FORT_API BOOL fort_conf_conn_is_tcp_udp(PCFORT_CONF_META_CONN conn)
{
    return conn->ip_proto == IpProto_UDP || conn->ip_proto == IpProto_TCP;
}

/* The reason of the blocked DNS port, else FORT_CONN_REASON_UNKNOWN */
inline static UCHAR fort_conf_conn_dns_port_reason(PCFORT_CONF_META_CONN conn)
{
    switch (conn->remote_port) {
    case FORT_CONF_DNS_PORT:
        return FORT_CONN_REASON_BLOCK_DNS;
    case FORT_CONF_DOT_PORT:
        return FORT_CONN_REASON_BLOCK_DOT;
    default:
        return FORT_CONN_REASON_UNKNOWN;
    }
}

inline static BOOL fort_conf_conn_dns_blocked(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (!(conf_flags.dns_forwarder_enabled && conf_flags.block_dns_ports))
        return FALSE;

    /* The Service's DNS Forwarder asks the upstream servers and is asked by the loopback */
    if (conn->is_fort_service || conn->is_loopback)
        return FALSE;

    if (conn->inbound || !fort_conf_conn_is_tcp_udp(conn))
        return FALSE;

    const UCHAR reason = fort_conf_conn_dns_port_reason(conn);
    if (reason == FORT_CONN_REASON_UNKNOWN)
        return FALSE;

    conn->reason = reason;
    return TRUE; /* block DNS */
}

inline static FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT fort_conf_conn_addr_group_opt(
        PCFORT_CONF_CONN_FILTER filter, UCHAR *zone_id)
{
    const FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt = {
        .zone_func = filter->funcs->zones_ip_included,
        .ctx = filter->ctx,
        .zone_id = zone_id,
    };

    return opt;
}

FORT_API void fort_conf_conn_set_local_net(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    UCHAR local_zone_id;
    const FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt =
            fort_conf_conn_addr_group_opt(filter, &local_zone_id);
    PCFORT_CONF_ADDR_GROUP addr_group =
            fort_conf_addr_group_ref(filter->conf, FORT_CONF_ADDR_GROUP_LAN);

    conn->is_local_net = (UINT16) !fort_conf_addr_group_ip_included(addr_group, conn, &opt);
}

inline static BOOL fort_conf_conn_inet_addr_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    const FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt =
            fort_conf_conn_addr_group_opt(filter, &conn->act.zone_id);
    PCFORT_CONF_ADDR_GROUP addr_group =
            fort_conf_addr_group_ref(filter->conf, FORT_CONF_ADDR_GROUP_INET);

    if (!fort_conf_addr_group_ip_included(addr_group, conn, &opt)) {
        conn->reason = FORT_CONN_REASON_IP_BLOCK_INET;
        return TRUE; /* block address */
    }

    if (fort_conf_addr_group_ip_listed(addr_group, conn, &opt, /*is_exclude=*/FALSE)) {
        conn->act.blocked = FALSE;
        conn->reason = FORT_CONN_REASON_IP_ALLOW_INET; /* allow address, collect traffic */
    }

    return FALSE;
}

/* The allowed LAN connection to or of the proxy's relay, or the loopback filtered by its App's
 * proxy, is decided by its App */
inline static BOOL fort_conf_conn_lan_app_decided(PCFORT_CONF_META_CONN conn)
{
    return conn->loopback_app_decided || fort_conf_conn_is_proxy(conn);
}

inline static BOOL fort_conf_conn_filter_flags_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    const FORT_CONF_FLAGS conf_flags = filter->conf_flags;

    if (conf_flags.block_traffic) {
        return TRUE; /* block all */
    }

    if (fort_conf_conn_dns_blocked(conn, conf_flags))
        return TRUE;

    /* LAN addresses */
    fort_conf_conn_set_local_net(filter, conn);

    if (fort_conf_conn_net_flags_filtered(conn, conf_flags)) {
        if (conn->act.blocked || !fort_conf_conn_lan_app_decided(conn))
            return TRUE; /* block net, allow LAN */

        conn->act.blocked = TRUE;
        return FALSE;
    }

    /* INET addresses */
    return fort_conf_conn_inet_addr_filtered(filter, conn);
}

/* Filter Disabled: the flow is associated to collect its traffic or to keep its proxy origin */
inline static BOOL fort_conf_conn_no_filter_flow(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (conf_flags.log_stat && conf_flags.log_stat_no_filter)
        return TRUE;

    /* The proxied or relay's flow keeps its origin for the reauthorization by the enabled filter */
    return fort_conf_conn_proxy_origin(conn);
}

FORT_API BOOL fort_conf_conn_flags_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn)
{
    conn->act.blocked = TRUE;
    conn->reason = FORT_CONN_REASON_UNKNOWN;

    const FORT_CONF_FLAGS conf_flags = filter->conf_flags;

    if (conf_flags.filter_enabled) {
        return fort_conf_conn_filter_flags_filtered(filter, conn);
    }

    conn->act.blocked = FALSE;

    if (!fort_conf_conn_no_filter_flow(conn, conf_flags))
        return TRUE; /* allow (Filter Disabled) */

    /* collect the traffic: the flow is logged */
    fort_conf_conn_set_local_net(filter, conn);

    return FALSE;
}
