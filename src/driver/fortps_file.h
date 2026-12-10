#ifndef FORTPS_FILE_H
#define FORTPS_FILE_H

#include "fortdrv.h"

#include "common/fortconf.h"

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_psfile_get(PFILE_OBJECT fileObject, PFORT_PSFILE file);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTPS_FILE_H
