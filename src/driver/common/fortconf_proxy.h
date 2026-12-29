#ifndef FORTCONF_PROXY_H
#define FORTCONF_PROXY_H

#include "fortconf_conn.h"

#if defined(__cplusplus)
extern "C" {
#endif

/* The master's proxy relay accepts the redirected connections on its port of their protocol */
FORT_API BOOL fort_conf_conn_is_relay_accept(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_RELAY_PORTS relay_ports);

/* The proxied or relay's connection is filtered by its origin */
FORT_API BOOL fort_conf_conn_proxy_origin(PCFORT_CONF_META_CONN conn);

/* Returns TRUE, when the App's connection isn't proxied as its App's proxy requires: blocks it.
 * The not redirected outbound one gets the App's proxy_id. */
FORT_API BOOL fort_conf_conn_proxy_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns TRUE, when the relay would drop the connection: blocks it whatever its process's file is,
 * so it doesn't wait for the file's check */
FORT_API BOOL fort_conf_conn_redirect_lost_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Permits hard the relay's connection by the Proxy reason */
FORT_API void fort_conf_conn_permit_proxy(PFORT_CONF_META_CONN conn);

/* Returns TRUE for the proxied or relay's connection, the relay's program known or not, the
 * proxied one's redirect lost or not */
FORT_API BOOL fort_conf_conn_is_proxy(PCFORT_CONF_META_CONN conn);

/* Returns TRUE, when the LAN connection allowed by fort_conf_conn_flags_filtered() may be required
 * to be proxied: check it by fort_conf_conn_proxy_blocked() with the App's data. */
FORT_API BOOL fort_conf_conn_lan_proxied(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn);

/* Returns TRUE, when the process's file, not checked yet, may give the outbound connection a
 * publisher's Program with another proxy, than the unknown Apps' one: even the one allowed by the
 * flags waits for the check, the one proxied already too */
FORT_API BOOL fort_conf_conn_file_proxy_differs(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns TRUE, when the loopback_app_decided connection is allowed: its App's proxy doesn't
 * filter the loopback and the locals aren't filtered. Else filter it: loopback_app_decided stays
 * set, when the App's proxy filters it, so it's decided by the App, as a proxied LAN connection. */
FORT_API BOOL fort_conf_conn_loopback_unfiltered(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns TRUE, when the reauthorized relay's flow, blocked by the decision, is permitted hard
 * instead: the client's side is cut anyway, the relay's close reaches the proxy. Call it after
 * the connection's decision; the flow keeps its context and its CONN isn't logged again. */
FORT_API BOOL fort_conf_conn_relay_kept(PFORT_CONF_META_CONN conn);

/* Returns TRUE, when the connection may be redirected to a proxy: the proxies are enabled, of TCP
 * or UDP, not loopback, not the Service's. Check it before fort_conf_conn_proxy_relayed(). */
FORT_API BOOL fort_conf_conn_proxy_redirectable(
        PCFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags);

/* Returns TRUE, when any proxy may take the connection: its protocol has a relay's port, of UDP a
 * proxy takes UDP, of a LAN address a proxy takes LAN. Check it before the App's lookup.
 * Sets the conn's is_local_net, when the connection has a relay's port. */
FORT_API BOOL fort_conf_conn_proxy_relayed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn);

/* Returns the relay's port of the connection's protocol, when the App's connection is redirected
 * to its proxy's relay; else 0 (of UDP: also when the proxy doesn't take UDP, or till the process's
 * file check, which may change its proxy: fort_conf_conn_file_proxy_differs(); also when the
 * proxy's Zones skip it, also of the DNS Client's UDP query by the proxy not selected). Call it
 * after fort_conf_conn_proxy_relayed(), which sets the conn's is_local_net, and with the conn's
 * paths and its host_zones_mask of the proxy with Zones. */
FORT_API UINT16 fort_conf_conn_proxy_relay_port(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns TRUE, when the proxy has Zones: checked by the remote IP after its other conditions */
FORT_API BOOL fort_conf_conn_proxy_zoned(PCFORT_CONF_CONN_FILTER filter, UCHAR proxy_id);

/* Returns TRUE, when the not redirected LAN connection allowed by the flags waits for its process's
 * file check: the file may change its proxy, or the App's proxy takes it, but the redirect passed
 * it (the UDP socket's other destination) till the check. Call it as
 * fort_conf_conn_proxy_relay_port(). */
FORT_API BOOL fort_conf_conn_lan_file_waited(
        PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

/* Returns the App's proxy, which takes its connection by the networks; else 0: the proxies are
 * disabled, the App has no proxy, the connection isn't redirectable or the proxy skips its LAN
 * address. The proxy's Zones and the relay's ports aren't checked. Sets the conn's is_local_net. */
FORT_API UCHAR fort_conf_conn_net_proxy_id(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_PROXY_H
