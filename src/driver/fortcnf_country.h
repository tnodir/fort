#ifndef FORTCNF_COUNTRY_H
#define FORTCNF_COUNTRY_H

#include "fortcnf.h"

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API PFORT_COUNTRY_TABLE fort_conf_countries_new(PCFORT_COUNTRY_TABLE countries, ULONG len);

FORT_API void fort_conf_countries_set(PFORT_DEVICE_CONF device_conf, PFORT_COUNTRY_TABLE countries);

FORT_API UINT16 fort_devconf_country_find(
        PFORT_DEVICE_CONF device_conf, PCFORT_CONF_META_CONN conn);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCNF_COUNTRY_H
