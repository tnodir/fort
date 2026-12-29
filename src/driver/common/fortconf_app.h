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

/* Finds the Program by the path only; the trusted publisher's one isn't asked */
FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        fort_conf_app_exe_find_func *exe_find_func, PVOID exe_context);

/* Is the Program checked by the process's file: by its publisher or its file's snapshot? */
FORT_API BOOL fort_conf_app_file_checked(const FORT_APP_DATA app_data);

/* Is the process's file needed to finish the Program's search? The inherited name's snapshot isn't
 * the process's file: its check_file is cleared, only its publisher is checked */
FORT_API BOOL fort_conf_app_file_needed(PCFORT_CONF conf, PFORT_APP_DATA app_data, BOOL inherited);

/* May the process's file give the unknown path a publisher's Program with another Proxy (or without
 * it), than the one of the unknown Apps? The direct connection, kept so by the unknown Apps' Proxy,
 * isn't changed by the Program without a Proxy */
FORT_API BOOL fort_conf_app_publisher_proxy_differs(
        PCFORT_CONF conf, PCFORT_APP_PATH path, BOOL direct);

/* Returns TRUE, when the found Program doesn't match the process's file: fills the mismatch */
FORT_API BOOL fort_conf_app_file_mismatch(
        const FORT_APP_DATA app_data, const FORT_APP_FILE file, PFORT_APP_FLAGS mismatch);

/* Checks the found Program's file or finds a publisher's Program by the path's mask: the mismatch,
 * when the path is listed by the other publishers' masks only */
FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_file_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        const FORT_CONF_APP_FIND_RESULT app, const FORT_APP_FILE file);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_APP_H
