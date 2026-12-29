#ifndef FORTCOUT_PROXY_H
#define FORTCOUT_PROXY_H

#include "fortdrv.h"

#include "common/fortconf_conn.h"

#include "fortcnf.h"
#include "fortcoutarg.h"

#if defined(__cplusplus)
extern "C" {
#endif

#if !defined(FORT_WIN7_COMPAT)

/* The proxied or relay's connection gets its original remote, the relay's its client's process */
FORT_API void fort_callout_proxy_fill_meta(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags);

/* The LAN connection allowed by the flags waits for its process's file, which may give it a Program
 * with another proxy or lets its proxy take it */
FORT_API BOOL fort_callout_proxy_lan_file_waited(
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_CONN_FILTER filter);

/* The LAN connection allowed by the flags is blocked, when its App's proxy takes the LAN */
FORT_API void fort_callout_proxy_check_lan(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter);

#else

inline static void fort_callout_proxy_fill_meta(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags)
{
    UNUSED(ca);
    UNUSED(cx);
    UNUSED(conf_flags);
}

inline static BOOL fort_callout_proxy_lan_file_waited(
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_CONN_FILTER filter)
{
    UNUSED(conn);
    UNUSED(filter);

    return FALSE;
}

inline static void fort_callout_proxy_check_lan(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    UNUSED(ca);
    UNUSED(conn);
    UNUSED(conf_ref);
    UNUSED(filter);
}

#endif

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_PROXY_H
