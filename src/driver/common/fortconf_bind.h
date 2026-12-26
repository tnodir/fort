#ifndef FORTCONF_BIND_H
#define FORTCONF_BIND_H

#include "fortconf_conn.h"

#if defined(__cplusplus)
extern "C" {
#endif

/* Returns TRUE with the address to bind the App's connection or socket to; FALSE: it's left as is,
 * inbound, not to be bound or its interface has no address of the IP version */
FORT_API BOOL fort_conf_conn_bind_ip(PCFORT_CONF_CONN_FILTER filter, PCFORT_CONF_META_CONN conn,
        const FORT_APP_DATA app_data, ip_addr_t *ip);

FORT_API BOOL fort_conf_conn_local_ip_equal(PCFORT_CONF_META_CONN conn, const ip_addr_t *ip);

/* Returns TRUE, when the App's connection of any direction isn't of its interface's address: blocks
 * it. The loopback and LAN ones aren't checked. */
FORT_API BOOL fort_conf_conn_bind_blocked(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_BIND_H
