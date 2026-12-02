#ifndef FORTCOUT_REDIR_H
#define FORTCOUT_REDIR_H

#include "fortdrv.h"

typedef enum FORT_REDIRECT_CALLOUT_ID_TYPE {
    FORT_REDIRECT_CONNECT4_ID = 0,
    FORT_REDIRECT_CONNECT6_ID,
    FORT_REDIRECT_CALLOUT_IDS_COUNT,
} FORT_REDIRECT_CALLOUT_ID_TYPE;

typedef struct fort_redirect
{
    UINT32 callout_ids[FORT_REDIRECT_CALLOUT_IDS_COUNT];

    HANDLE handle; /* the provider's redirect handle */
} FORT_REDIRECT, *PFORT_REDIRECT;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API NTSTATUS fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device);

FORT_API void fort_callout_redir_remove(PFORT_REDIRECT redirect);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_REDIR_H
