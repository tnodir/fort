#ifndef FORTCOUT_REDIR_H
#define FORTCOUT_REDIR_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "fortstat.h"
#include "forttds.h"

#define FORT_REDIRECT_ENDPOINTS_MAX    4096 /* of each kind */
#define FORT_REDIRECT_ENDPOINT_SECONDS 10

typedef enum FORT_REDIRECT_CALLOUT_ID_TYPE {
    FORT_REDIRECT_CONNECT4_ID = 0,
    FORT_REDIRECT_CONNECT6_ID,
    FORT_REDIRECT_CALLOUT_IDS_COUNT,
} FORT_REDIRECT_CALLOUT_ID_TYPE;

/* The relay's connection to the proxy for the redirected connection's process */
typedef struct fort_redirect_endpoint
{
    tommy_hashdyn_node node; /* in the map, or in the free list */
    tommy_node expire_node;

    UCHAR relay : 1; /* counted as the relay's */

    INT64 expire_time;

    UINT64 endpoint_handle; /* the socket's: equal at the redirect and ALE auth layers */

    FORT_FLOW_ORIGIN origin; /* the original remote; the relay's: and the client's process */
} FORT_REDIRECT_ENDPOINT, *PFORT_REDIRECT_ENDPOINT;

typedef const FORT_REDIRECT_ENDPOINT *PCFORT_REDIRECT_ENDPOINT;

typedef struct fort_redirect
{
    UINT32 callout_ids[FORT_REDIRECT_CALLOUT_IDS_COUNT];

    /* The endpoints_map's by their relay flag: one kind's burst doesn't block the other */
    UINT32 endpoints_counts[2];

    HANDLE handle; /* the provider's redirect handle */

    /* Filled by the redirect classify, taken by the ALE auth's one: it can't tell the relay's
     * connection by itself, as the connection isn't redirected there */
    tommy_list free_endpoints;
    tommy_list expire_endpoints; /* the oldest first: of the same lifetime */
    tommy_arrayof endpoints;
    tommy_hashdyn endpoints_map; /* by the endpoint handle */

    KSPIN_LOCK lock;
} FORT_REDIRECT, *PFORT_REDIRECT;

#if defined(__cplusplus)
extern "C" {
#endif

#if !defined(FORT_WIN7_COMPAT)

FORT_API void fort_redirect_open(PFORT_REDIRECT redirect);

FORT_API void fort_redirect_close(PFORT_REDIRECT redirect);

#endif

FORT_API void fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device);

FORT_API void fort_callout_redir_remove(PFORT_REDIRECT redirect);

#if !defined(FORT_WIN7_COMPAT)

/* Returns the connection's redirect state, sets the context of the one redirected by self */
FORT_API FWPS_CONNECTION_REDIRECT_STATE fort_redirect_state(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_PROXY_REDIRECT_CONTEXT *ctx);

/* The connection's socket's endpoint handle: 0 when absent */
FORT_API UINT64 fort_redirect_endpoint_handle(const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues);

/* The redirected connection's original remote; the relay's: and the client's process */
FORT_API void fort_redirect_context_origin(
        PCFORT_PROXY_REDIRECT_CONTEXT ctx, BOOL relay, PFORT_FLOW_ORIGIN origin);

/* The relay's connection's origin: FALSE for another connection */
FORT_API BOOL fort_redirect_endpoint_origin(PFORT_REDIRECT redirect,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PCFORT_CONF_META_CONN conn,
        PFORT_FLOW_ORIGIN origin);

#endif

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_REDIR_H
