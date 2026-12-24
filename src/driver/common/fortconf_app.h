#ifndef FORTCONF_APP_H
#define FORTCONF_APP_H

#include "fortconf.h"

typedef FORT_CONF_APP_FIND_RESULT fort_conf_app_exe_find_func(
        PCFORT_CONF conf, PVOID context, PCFORT_APP_PATH path);

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API BOOL fort_conf_app_exe_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path);

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_entry_find_result(PCFORT_APP_ENTRY app_entry);

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_exe_find(
        PCFORT_CONF conf, PVOID context, PCFORT_APP_PATH path);

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        fort_conf_app_exe_find_func *exe_find_func, PVOID exe_context);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_APP_H
