#ifndef FORTCOUT_ALE_H
#define FORTCOUT_ALE_H

#include "fortdrv.h"

#include "common/fortconf_conn.h"

#include "fortcnf.h"
#include "fortcoutarg.h"

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API void fort_callout_fill_meta_ip(PCFORT_CALLOUT_ARG ca, UCHAR ipIndex, ip_addr_t *ip);

/* Also by the IPv4 loopback's whole network: for the layers before ALE auth */
FORT_API BOOL fort_callout_ale_remote_loopback(PCFORT_CONF_META_CONN conn, UINT32 classify_flags);

/* The redirect layers' metadata has no process path: their ALE_APP_ID has it; NULL when absent */
FORT_API const FWP_BYTE_BLOB *fort_callout_ale_app_id(
        const FWPS_INCOMING_VALUES0 *inFixedValues, UCHAR appIdIndex);

/* The connection's process: the Service's one too */
FORT_API void fort_callout_ale_set_conn_proc(PFORT_CONF_META_CONN conn, UINT32 process_id);

FORT_API void fort_callout_ale_fill_meta_conn_proc(
        PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn);

/* The reauthorized flow's origin, filled on demand */
FORT_API PCFORT_FLOW_ORIGIN fort_callout_ale_reauth_origin(PFORT_CALLOUT_ALE_EXTRA cx);

FORT_API FORT_APP_DATA fort_callout_ale_conf_path_app_data(
        PFORT_CONF_META_CONN conn, const FWP_BYTE_BLOB *metaPath, PFORT_CONF_REF conf_ref);

FORT_API FORT_APP_DATA fort_callout_ale_conf_app_data(
        PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref);

/* Requests the process's file's check for the Program found by the path, again if recheck and it's
 * checked for another one */
FORT_API NTSTATUS fort_callout_ale_file_request(
        PCFORT_CONF_META_CONN conn, PFORT_IRP_INFO irp_info, BOOL recheck);

FORT_API BOOL fort_callout_ale_log_conn_check(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags);

FORT_API FORT_CONF_CONN_FILTER fort_callout_ale_conn_filter(
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags);

FORT_API BOOL fort_callout_ale_conn_decide(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter);

/* Frees the connection's path and releases its process's names */
FORT_API void fort_callout_ale_conn_free(PFORT_CONF_META_CONN conn);

FORT_API UINT32 fort_callout_ale_classify_flags(PCFORT_CALLOUT_ARG ca);

FORT_API void NTAPI fort_callout_ale_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PVOID layerData,
        const FWPS_FILTER0 *filter, UINT64 flowContext, FWPS_CLASSIFY_OUT0 *classifyOut);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUT_ALE_H
