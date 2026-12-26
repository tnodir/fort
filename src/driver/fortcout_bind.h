#ifndef FORTCOUT_BIND_H
#define FORTCOUT_BIND_H

#include "fortdrv.h"

#include "common/fortconf.h"

typedef enum FORT_BIND_CALLOUT_ID_TYPE {
    FORT_BIND_UDP4_ID = 0,
    FORT_BIND_UDP6_ID,
    FORT_BIND_TCP4_ID,
    FORT_BIND_TCP6_ID,
    FORT_BIND_CALLOUT_IDS_COUNT,
} FORT_BIND_CALLOUT_ID_TYPE;

typedef struct fort_bind
{
    UINT32 callout_ids[FORT_BIND_CALLOUT_IDS_COUNT];
} FORT_BIND, *PFORT_BIND;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_callout_bind_install(PFORT_BIND bind, PDEVICE_OBJECT device);

FORT_API void fort_callout_bind_remove(PFORT_BIND bind);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_BIND_H
