#ifndef FORTCOUT_PROXY_H
#define FORTCOUT_PROXY_H

#include "fortdrv.h"

#include "fortcoutarg.h"

#if defined(__cplusplus)
extern "C" {
#endif

#if !defined(FORT_WIN7_COMPAT)

/* The proxied or relay's connection gets its original remote, the relay's its client's process */
FORT_API void fort_callout_proxy_fill_meta(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags);

#else

inline static void fort_callout_proxy_fill_meta(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags)
{
    UNUSED(ca);
    UNUSED(cx);
    UNUSED(conf_flags);
}

#endif

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_PROXY_H
