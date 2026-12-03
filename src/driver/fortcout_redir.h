#ifndef FORTCOUT_REDIR_H
#define FORTCOUT_REDIR_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "fortstat.h"

#define FORT_REDIRECT_RELAYS_MAX    64
#define FORT_REDIRECT_RELAY_SECONDS 10

typedef enum FORT_REDIRECT_CALLOUT_ID_TYPE {
    FORT_REDIRECT_CONNECT4_ID = 0,
    FORT_REDIRECT_CONNECT6_ID,
    FORT_REDIRECT_CALLOUT_IDS_COUNT,
} FORT_REDIRECT_CALLOUT_ID_TYPE;

/* The relay's connection to the proxy for the redirected connection's process */
typedef struct fort_redirect_relay
{
    INT64 expire_time;

    UINT64 endpoint_handle; /* the relay's socket: equal at the redirect and ALE auth layers */

    FORT_FLOW_ORIGIN origin; /* the client's process and its original remote */
} FORT_REDIRECT_RELAY, *PFORT_REDIRECT_RELAY;

typedef const FORT_REDIRECT_RELAY *PCFORT_REDIRECT_RELAY;

typedef struct fort_redirect
{
    UINT32 callout_ids[FORT_REDIRECT_CALLOUT_IDS_COUNT];

    HANDLE handle; /* the provider's redirect handle */

    /* Filled by the redirect classify, taken by the ALE auth's one: it can't tell the relay's
     * connection by itself, as the connection isn't redirected there */
    FORT_REDIRECT_RELAY relays[FORT_REDIRECT_RELAYS_MAX];

    KSPIN_LOCK lock;
} FORT_REDIRECT, *PFORT_REDIRECT;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API NTSTATUS fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device);

FORT_API void fort_callout_redir_remove(PFORT_REDIRECT redirect);

#if !defined(FORT_WIN7_COMPAT)

/* Returns the connection's redirect state, sets the context of the one redirected by self */
FORT_API FWPS_CONNECTION_REDIRECT_STATE fort_redirect_state(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_PROXY_REDIRECT_CONTEXT *ctx);

/* The relay's connection's origin: FALSE for another connection */
FORT_API BOOL fort_redirect_relay_origin(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PFORT_FLOW_ORIGIN origin);

#endif

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_REDIR_H
