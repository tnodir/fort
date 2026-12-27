#ifndef FORTCOUT_H
#define FORTCOUT_H

#include "fortdrv.h"

#include "common/fortconf.h"

/* The redirect layers' callout */
typedef struct fort_redirect_callout
{
    const GUID *key;
    FWPS_CALLOUT_CLASSIFY_FN1 classifyFn;
} FORT_REDIRECT_CALLOUT, *PFORT_REDIRECT_CALLOUT;

typedef const FORT_REDIRECT_CALLOUT *PCFORT_REDIRECT_CALLOUT;

/* The redirect layer's writable request */
typedef struct fort_callout_request
{
    UINT64 classifyHandle;
    PVOID data; /* FWPS_CONNECT_REQUEST0 or FWPS_BIND_REQUEST0 by the layer */
} FORT_CALLOUT_REQUEST, *PFORT_CALLOUT_REQUEST;

typedef const FORT_CALLOUT_REQUEST *PCFORT_CALLOUT_REQUEST;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_callout_classify_block(FWPS_CLASSIFY_OUT0 *classifyOut);

FORT_API void fort_callout_classify_drop(FWPS_CLASSIFY_OUT0 *classifyOut);

FORT_API void fort_callout_classify_permit(
        const FWPS_FILTER0 *filter, FWPS_CLASSIFY_OUT0 *classifyOut);

FORT_API void fort_callout_classify_permit_hard(FWPS_CLASSIFY_OUT0 *classifyOut);

FORT_API void fort_callout_classify_continue(FWPS_CLASSIFY_OUT0 *classifyOut);

/* Acquires the redirect layer's request to modify; on success it must be ended */
FORT_API NTSTATUS fort_callout_request_begin(const void *classifyContext, UINT64 filterId,
        FWPS_CLASSIFY_OUT0 *classifyOut, PFORT_CALLOUT_REQUEST request);

/* Applies the request, modified or not, and releases it */
FORT_API void fort_callout_request_end(PCFORT_CALLOUT_REQUEST request);

/* Sets the address's IP only: its port and the IPv6 scope are kept */
FORT_API void fort_callout_set_address_ip(
        SOCKADDR_STORAGE *address, BOOL isIPv6, const ip_addr_t *ip);

/* Registers the redirect layers' callout; the index is of the error's event */
FORT_API NTSTATUS fort_callout_register_redirect(
        PDEVICE_OBJECT device, PCFORT_REDIRECT_CALLOUT rc, PUINT32 calloutId, UINT32 index);

FORT_API NTSTATUS fort_callout_install(PDEVICE_OBJECT device);

FORT_API void fort_callout_unregister(PUINT32 calloutId);

FORT_API void fort_callout_remove(void);

FORT_API NTSTATUS fort_callout_force_reauth(void);

FORT_API void fort_callout_timer(void);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_H
