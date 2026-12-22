#ifndef FORTPS_FILE_H
#define FORTPS_FILE_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "common/fortlog.h"

#include "fortps.h"

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_psfile_get(PFILE_OBJECT fileObject, PFORT_PSFILE file);

/* Returns FALSE, when the process's file isn't checked yet for the Program of app_id; fills the
 * checked one, if app_file; the System's and unknown processes have no file */
FORT_API BOOL fort_pstree_proc_file_checked(
        PFORT_PSTREE ps_tree, DWORD processId, UINT32 app_id, PFORT_APP_FILE app_file);

/* Returns FALSE, when the process's file isn't checked yet for any Program; fills the last check */
FORT_API BOOL fort_pstree_proc_file_answered(
        PFORT_PSTREE ps_tree, DWORD processId, PFORT_APP_FILE app_file);

/* Returns TRUE, when the process's file is to be checked by the service for the header's Program,
 * again if recheck and it's checked for another one: fills the header's process and file */
FORT_API BOOL fort_pstree_proc_file_request(
        PFORT_PSTREE ps_tree, DWORD processId, PFORT_LOG_PROC_SIGN_HEADER header, BOOL recheck);

/* Returns TRUE, when the process's file is being checked by the service */
FORT_API BOOL fort_pstree_proc_file_requested(PFORT_PSTREE ps_tree, DWORD processId);

/* The process's PROC_SIGN isn't logged */
FORT_API void fort_pstree_proc_file_unrequest(PFORT_PSTREE ps_tree, DWORD processId);

/* The processes' files are checked by the service: returns the count of the found processes, moved
 * to the array's start */
FORT_API UINT32 fort_pstree_procs_file_set(
        PFORT_PSTREE ps_tree, PFORT_PROC_PUBLISHER procs, UINT32 count);

/* Requests the started process's file's check before its first connection: of the exact path's
 * Program, or when the file may be of a publisher's mask with another proxy, as the connect can't
 * wait for its redirect (Windows 7 has none) */
FORT_API void fort_pstree_proc_start_file_request(UINT32 process_id);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTPS_FILE_H
