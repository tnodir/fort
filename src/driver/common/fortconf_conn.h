#ifndef FORTCONF_CONN_H
#define FORTCONF_CONN_H

#include "fortconf.h"

#define FORT_CONF_LOOPBACK_IP4      0x7F000001 /* 127.0.0.1 */
#define FORT_CONF_LOOPBACK_IP6_HI64 0x0100000000000000ULL /* [::1]: its last byte */

#define FORT_CONF_DNS_PORT   53
#define FORT_CONF_DOT_PORT   853 /* DNS over TLS (TCP) and over QUIC (UDP) */
#define FORT_CONF_HTTPS_PORT 443 /* HTTP/3 (QUIC): DNS over it too */

typedef BOOL fort_conf_zones_conn_filtered_func(
        void *ctx, PCFORT_CONF_META_CONN conn, PFORT_CONF_ZONES_CONN_FILTERED_OPT opt);

typedef BOOL fort_conf_app_rule_conn_filtered_func(
        void *ctx, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule);

typedef BOOL fort_conf_rules_glob_conn_filtered_func(
        void *ctx, PFORT_CONF_META_CONN conn, BOOL is_post);

typedef BOOL fort_conf_groups_mask_blocked_func(void *ctx, UINT32 groups_mask);

typedef BOOL fort_conf_groups_rules_conn_filtered_func(
        void *ctx, PFORT_CONF_META_CONN conn, UINT32 groups_mask);

/* Access to the Zones, Rules and Groups: the driver locks them on each call */
typedef struct fort_conf_conn_filter_funcs
{
    fort_conf_zones_ip_included_func *zones_ip_included;
    fort_conf_zones_conn_filtered_func *zones_conn_filtered;
    fort_conf_app_rule_conn_filtered_func *app_rule_conn_filtered;
    fort_conf_rules_glob_conn_filtered_func *rules_glob_conn_filtered;
    fort_conf_groups_mask_blocked_func *groups_mask_blocked;
    fort_conf_groups_rules_conn_filtered_func *groups_rules_conn_filtered;
} FORT_CONF_CONN_FILTER_FUNCS, *PFORT_CONF_CONN_FILTER_FUNCS;

typedef const FORT_CONF_CONN_FILTER_FUNCS *PCFORT_CONF_CONN_FILTER_FUNCS;

typedef struct fort_conf_conn_filter
{
    FORT_CONF_FLAGS conf_flags;

    PCFORT_CONF conf;

    PCFORT_CONF_CONN_FILTER_FUNCS funcs;
    void *ctx; /* the funcs' context */
} FORT_CONF_CONN_FILTER, *PFORT_CONF_CONN_FILTER;

typedef const FORT_CONF_CONN_FILTER *PCFORT_CONF_CONN_FILTER;

#if defined(__cplusplus)
extern "C" {
#endif

/* Returns TRUE, when the local (loopback or broadcast) connection is allowed without the Conf.
 * The outbound loopback, which may be decided by its App (loopback_app_decided), isn't: check it
 * by fort_conf_conn_loopback_unfiltered() with the App's data first. */
FORT_API BOOL fort_conf_conn_local_allowed(PFORT_CONF_META_CONN conn,
        const FORT_CONF_FLAGS conf_flags, const FORT_CONF_RELAY_PORTS relay_ports,
        BOOL filter_loopback);

/* Is the query to the DNS Forwarder, allowed by fort_conf_conn_local_allowed(), to be logged */
FORT_API BOOL fort_conf_conn_dns_query_logged(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags);

/* Returns TRUE, when the connection is decided by the Conf's flags and addresses.
 * Returns FALSE for the allowed one (act.blocked is unset), whose traffic is collected. */
FORT_API BOOL fort_conf_conn_flags_filtered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn);

/* Returns TRUE, when the connection is allowed by the Filter Mode and the App's data, and is
 * proxied as its App's proxy requires.
 * Call it only after fort_conf_conn_flags_filtered() returned FALSE: it relies on the conn's
 * act.blocked and is_local_net. Then check the conn's ask_to_connect and ignore too. */
FORT_API BOOL fort_conf_conn_app_allowed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns TRUE, when the asked connection allowed by the user (the reason) is proxied as its App's
 * proxy requires: else blocks it as fort_conf_conn_app_allowed() would the allowed one. */
FORT_API BOOL fort_conf_conn_ask_allowed(PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn,
        const FORT_APP_DATA app_data, UCHAR reason);

/* WinHTTP's HTTP/3 is sent by the System's thread (the kernel's QUIC), not by the Service's */
FORT_API BOOL fort_conf_conn_dns_http3_allowed(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn);

FORT_API BOOL fort_conf_conn_is_tcp_udp(PCFORT_CONF_META_CONN conn);

/* Sets the conn's is_local_net by the LAN addresses */
FORT_API void fort_conf_conn_set_local_net(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn);

/* Returns TRUE, when the unknown (logged or by the Program's file mismatch) or alerted App is asked
 * by Ask to Connect */
FORT_API BOOL fort_conf_app_asked(const FORT_CONF_FLAGS conf_flags, const FORT_APP_DATA app_data);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_CONN_H
