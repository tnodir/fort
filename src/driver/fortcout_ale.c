/* Fort Firewall Callouts: ALE */

#include "fortcout_ale.h"

#include "common/fortconf_conn.h"
#include "common/fortconf_proxy.h"
#include "common/fortdef.h"

#include "fortcnf_conf.h"
#include "fortcnf_country.h"
#include "fortcnf_group.h"
#include "fortcnf_host.h"
#include "fortcnf_rule.h"
#include "fortcnf_zone.h"
#include "fortcout.h"
#include "fortcout_proxy.h"
#include "fortcoutarg.h"
#include "fortdbg.h"
#include "fortdev.h"
#include "fortpkt.h"
#include "fortps.h"
#include "fortps_file.h"
#include "forttrace.h"
#include "fortutl.h"

inline static void fort_callout_ale_set_app_flags(
        PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    conn->app_data_filled = TRUE;
    conn->app.data = app_data;
}

inline static void fort_callout_ale_fill_meta_path_real(PFORT_CONF_META_CONN conn,
        const FORT_APP_PATH processPath, const FORT_APP_PATH_DRIVE ps_drive)
{
    PFORT_PATH_BUFFER pb = &conn->path_buf;
    PFORT_APP_PATH path = &pb->path;

    const DWORD size = processPath.len + sizeof(WCHAR); /* with terminating zero */

    if (size > FORT_PATH_BUFFER_DATA_MIN_SIZE) {
        if (!fort_path_buffer_alloc(pb, size))
            return;

        path->buffer = pb->buffer;
    } else {
        path->buffer = pb->data;
    }

    path->len = processPath.len;

    RtlCopyMemory((PVOID) path->buffer, processPath.buffer, size);

    fort_path_drive_adjust(path, ps_drive);

    conn->real_path = *path;
}

inline static const FWP_BYTE_BLOB *fort_callout_meta_process_path_blob(
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues)
{
    return FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_PROCESS_PATH)
            ? inMetaValues->processPath
            : NULL;
}

/* The path is followed by its terminating zero */
inline static FORT_APP_PATH fort_callout_meta_process_path(const FWP_BYTE_BLOB *processPath)
{
    if (processPath != NULL && processPath->size >= sizeof(WCHAR)) {
        const FORT_APP_PATH path = {
            .len = (UINT16) (processPath->size - sizeof(WCHAR)), /* chop terminating zero */
            .buffer = processPath->data,
        };

        return path;
    }

    const FORT_APP_PATH emptyPath = {
        .len = 0,
        .buffer = L"",
    };

    return emptyPath;
}

inline static FORT_APP_PATH fort_callout_system_process_path(void)
{
    const FORT_APP_PATH path = {
        .len = sizeof(L"System") - sizeof(WCHAR), /* chop terminating zero */
        .buffer = L"System",
    };

    return path;
}

/* The path is followed by its terminating zero */
inline static FORT_APP_PATH fort_callout_ale_process_path(
        PCFORT_CONF_META_CONN conn, const FWP_BYTE_BLOB *metaPath)
{
    if (conn->image_name != NULL) {
        return fort_psname_path(conn->image_name);
    }

    /* The meta path of the relay's connection is the Service's */
    return conn->proxy_relay ? fort_callout_system_process_path()
                             : fort_callout_meta_process_path(metaPath);
}

static void fort_callout_ale_fill_meta_path(
        PFORT_CONF_META_CONN conn, const FWP_BYTE_BLOB *metaPath)
{
    const FORT_APP_PATH processPath = fort_callout_ale_process_path(conn, metaPath);

    PFORT_APP_PATH path = &conn->path;
    *path = processPath;

    PFORT_APP_PATH real_path = &conn->real_path;
    *real_path = *path;

    FORT_PS_OPT ps_opt = { 0 };

    conn->ps_name =
            fort_pstree_get_proc_name(&fort_device()->ps_tree, conn->process_id, path, &ps_opt);

    if (conn->ps_name != NULL) {

        const BOOL inherited = (ps_opt.flags & FORT_PSNODE_NAME_INHERITED) != 0;
        if (!inherited) {
            *real_path = *path;
            return;
        }

        conn->inherited = TRUE;
    }

    fort_callout_ale_fill_meta_path_real(conn, processPath, ps_opt.path_drive);

    if (!conn->inherited) {
        *path = *real_path;
    }
}

inline static void fort_callout_fill_meta_port(PCFORT_CALLOUT_ARG ca, UCHAR portIndex, UINT16 *port)
{
    const FWP_VALUE0 value = ca->inFixedValues->incomingValue[portIndex].value;

    *port = value.uint16;
}

FORT_API void fort_callout_fill_meta_ip(PCFORT_CALLOUT_ARG ca, UCHAR ipIndex, ip_addr_t *ip)
{
    const FWP_VALUE0 value = ca->inFixedValues->incomingValue[ipIndex].value;

    if (ca->isIPv6) {
        RtlCopyMemory(ip->v6.data, value.byteArray16, sizeof(ip6_addr_t));
    } else {
        ip->v4 = value.uint32;
    }
}

FORT_API BOOL fort_callout_ale_remote_loopback(PCFORT_CONF_META_CONN conn, UINT32 classify_flags)
{
    if ((classify_flags & FWP_CONDITION_FLAG_IS_LOOPBACK) != 0)
        return TRUE;

    return !conn->isIPv6 && (conn->remote_ip.v4 >> 24) == 127;
}

FORT_API const FWP_BYTE_BLOB *fort_callout_ale_app_id(
        const FWPS_INCOMING_VALUES0 *inFixedValues, UCHAR appIdIndex)
{
    const FWP_VALUE0 *value = &inFixedValues->incomingValue[appIdIndex].value;

    if (value->type != FWP_BYTE_BLOB_TYPE)
        return NULL;

    const FWP_BYTE_BLOB *appId = value->byteBlob;

    return (appId != NULL && appId->size >= sizeof(WCHAR)) ? appId : NULL;
}

FORT_API void fort_callout_ale_set_conn_proc(PFORT_CONF_META_CONN conn, UINT32 process_id)
{
    conn->process_id = process_id;

    const UINT32 client_process_id = fort_device()->client_process_id;

    conn->is_fort_service = (client_process_id != 0 && process_id == client_process_id);
}

FORT_API void fort_callout_ale_fill_meta_conn_proc(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn)
{
    const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues = ca->inMetaValues;

    const UINT32 process_id =
            FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_PROCESS_ID)
            ? (UINT32) inMetaValues->processId
            : 0;

    fort_callout_ale_set_conn_proc(conn, process_id);
}

#if defined(FORT_WIN7_COMPAT)

/* KeIsExecutingDpc() exists since Windows 10 1803: only the outbound packet is sent from the
 * injector's thread, the inbound one is processed in an arbitrary (DPC) context */
inline static BOOL fort_callout_ale_in_sender_context(PCFORT_CALLOUT_ARG ca)
{
    return !ca->inbound;
}

#else

inline static BOOL fort_callout_ale_in_sender_context(PCFORT_CALLOUT_ARG ca)
{
    UNUSED(ca);

    return !KeIsExecutingDpc();
}

#endif

#define FORT_ICMP_ECHO_REQUEST   8
#define FORT_ICMPV6_ECHO_REQUEST 128

/* The outbound ICMP echo request, sent by the stack on a process's request (IcmpSendEcho()) */
inline static BOOL fort_callout_ale_is_icmp_echo_request(PCFORT_CONF_META_CONN conn)
{
    if (conn->inbound)
        return FALSE;

    /* The ICMP type is in the local port's field */
    switch (conn->ip_proto) {
    case IpProto_ICMP:
        return conn->local_port == FORT_ICMP_ECHO_REQUEST;
    case IpProto_ICMPV6:
        return conn->local_port == FORT_ICMPV6_ECHO_REQUEST;
    default:
        return FALSE;
    }
}

/* The packet is sent in a user process's thread: injected by another driver (e.g. by WinDivert)
 * or the ICMP echo request */
inline static BOOL fort_callout_ale_sent_by_proc(PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (!fort_packet_injected_by_other(ca) && !fort_callout_ale_is_icmp_echo_request(conn))
        return FALSE;

    return fort_callout_ale_in_sender_context(ca) && !PsIsSystemThread(PsGetCurrentThread());
}

static void fort_callout_ale_set_sender(PFORT_CONF_META_CONN conn, UINT32 process_id)
{
    conn->image_name = fort_pstree_get_proc_image_name(&fort_device()->ps_tree, process_id);

    if (conn->image_name == NULL)
        return; /* the System's packet */

    conn->process_id = process_id;
    conn->sent_by_proc = TRUE;
    conn->injected = !fort_callout_ale_is_icmp_echo_request(conn);
}

static void fort_callout_ale_fill_meta_sender_new(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn)
{
    if (!fort_callout_ale_sent_by_proc(ca, conn))
        return;

    const UINT32 process_id = (UINT32) (ptrdiff_t) PsGetCurrentProcessId();

    fort_callout_ale_set_sender(conn, process_id);
}

/* The reauthorization or the re-injected packet of the completed pending connection */
inline static BOOL fort_callout_ale_is_reauth(PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    return conn->is_reauth || fort_packet_injected_by_self(ca);
}

/* The flow's origin, else the decided pending connection's one: no flow context yet */
static void fort_callout_ale_flow_origin(PFORT_CALLOUT_ALE_EXTRA cx)
{
    const UINT64 flow_id = cx->conn.flow_id;

    if (fort_flow_origin(&fort_device()->stat, flow_id, &cx->origin))
        return;

    fort_pending_flow_origin(
            &fort_device()->pending, flow_id, &cx->origin, &cx->reauth_endpoint_handle);
}

FORT_API PCFORT_FLOW_ORIGIN fort_callout_ale_reauth_origin(PFORT_CALLOUT_ALE_EXTRA cx)
{
    if (!cx->origin.data_filled) {
        fort_callout_ale_flow_origin(cx);
        cx->origin.data_filled = TRUE;
    }

    return &cx->origin;
}

/* The reauthorized flow keeps its process */
static void fort_callout_ale_fill_meta_sender_reauth(PFORT_CALLOUT_ALE_EXTRA cx)
{
    PCFORT_FLOW_ORIGIN origin = fort_callout_ale_reauth_origin(cx);

    if (origin->sender_process_id == 0)
        return;

    fort_callout_ale_set_sender(&cx->conn, origin->sender_process_id);
}

/* The System's packet, sent in a process's thread, is of the sending process */
inline static void fort_callout_ale_fill_meta_sender(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    /* The relay's connection is of its client's process already */
    if (conn->process_id != FORT_SYSTEM_PROCESS_ID || conn->proxy_relay)
        return;

    if (fort_callout_ale_is_reauth(ca, conn)) {
        fort_callout_ale_fill_meta_sender_reauth(cx);
    } else {
        fort_callout_ale_fill_meta_sender_new(ca, conn);
    }
}

static void fort_callout_ale_fill_meta_conn(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn)
{
    conn->flow_id = ca->inMetaValues->flowHandle;

    conn->profile_id = ca->inFixedValues->incomingValue[ca->fi->profileId].value.uint8;

    conn->ip_proto = ca->inFixedValues->incomingValue[ca->fi->ipProto].value.uint8;

    fort_callout_fill_meta_port(ca, ca->fi->localPort, &conn->local_port);
    fort_callout_fill_meta_ip(ca, ca->fi->localIp, &conn->local_ip);
}

/* The process's file checked for the found Program: none for the System's connections or without
 * the service */
static BOOL fort_callout_ale_proc_file(PCFORT_CONF_META_CONN conn, PFORT_APP_FILE file)
{
    if (!fort_device_opened())
        return TRUE;

    PFORT_PSTREE ps_tree = &fort_device()->ps_tree;

    if (fort_pstree_proc_file_checked(ps_tree, conn->process_id, conn->app.data.app_id, file))
        return TRUE;

    /* The reauthorization can't wait: it's decided by the file's check for another Program, the
     * process's next connection requests the check again */
    return conn->is_reauth && fort_pstree_proc_file_answered(ps_tree, conn->process_id, file);
}

static void fort_callout_ale_conf_app_file(PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref)
{
    /* The service checks the files itself: its connections don't wait for its own file */
    if (conn->is_fort_service)
        return;

    PCFORT_CONF conf = &conf_ref->conf;

    if (!fort_conf_app_file_needed(conf, &conn->app.data, conn->inherited))
        return;

    FORT_APP_FILE file = { 0 };

    if (!fort_callout_ale_proc_file(conn, &file)) {
        conn->file_unknown = TRUE;
        return;
    }

    conn->file_unverified = (UINT16) file.unverified;

    conn->app = fort_conf_app_file_find(conf, &conn->path, conn->app, file);
}

FORT_API FORT_APP_DATA fort_callout_ale_conf_path_app_data(
        PFORT_CONF_META_CONN conn, const FWP_BYTE_BLOB *metaPath, PFORT_CONF_REF conf_ref)
{
    if (conn->app_data_filled) {
        return conn->app.data;
    }

    fort_callout_ale_fill_meta_path(conn, metaPath);

    conn->app = fort_conf_app_find(&conf_ref->conf, &conn->path, fort_conf_exe_find, conf_ref);

    fort_callout_ale_conf_app_file(conn, conf_ref);

    conn->app_data_filled = TRUE;

    return conn->app.data;
}

FORT_API FORT_APP_DATA fort_callout_ale_conf_app_data(
        PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref)
{
    const FWP_BYTE_BLOB *metaPath = fort_callout_meta_process_path_blob(ca->inMetaValues);

    return fort_callout_ale_conf_path_app_data(conn, metaPath, conf_ref);
}

inline static BOOL fort_callout_ale_associate_flow_log(
        PFORT_CALLOUT_ALE_EXTRA cx, PFORT_CONF_META_CONN conn)
{
    const NTSTATUS status = fort_buffer_conn_write(
            &fort_device()->buffer, conn, &cx->irp_info, FORT_BUFFER_CONN_WRITE_PROC_NEW);

    /* Log the process again by its next flow */
    if (!NT_SUCCESS(status)) {
        fort_flow_proc_unlog(&fort_device()->stat, conn->process_id);
        return FALSE;
    }

    fort_flow_proc_written(&fort_device()->stat, conn);
    return TRUE;
}

/* Is the process's PROC_NEW in the log before the connection's CONN? */
inline static BOOL fort_callout_ale_associate_flow_proc_logged(PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_META_CONN conn, const FORT_FLOW_PROC_LOG_TYPE proc_log)
{
    switch (proc_log) {
    case FORT_FLOW_PROC_LOG_NEW:
        return fort_callout_ale_associate_flow_log(cx, conn);
    case FORT_FLOW_PROC_LOG_WRITTEN:
        return TRUE;
    default:
        return FALSE; /* another connection logs it */
    }
}

inline static BOOL fort_callout_ale_associate_flow(
        PFORT_CALLOUT_ALE_EXTRA cx, PFORT_CONF_META_CONN conn)
{
    FORT_FLOW_ASSOC assoc = { 0 };

    const NTSTATUS status = fort_flow_associate(&fort_device()->stat, conn, &assoc);

    if (status == FORT_STATUS_FLOW_SKIP)
        return FALSE; /* the stat is closed or not yet enabled */

    if (!NT_SUCCESS(status)) {
        if (status != FORT_STATUS_FLOW_BLOCK) {
            LOG("Classify v4: Flow assoc. error: %x\n", status);
            TRACE(FORT_CALLOUT_FLOW_ASSOC_ERROR, status, 0, 0);
        }

        conn->reason = FORT_CONN_REASON_REAUTH;
        return TRUE; /* block (Error) */
    }

    /* The flow's CONN is logged once, not on each reauthorization */
    conn->act.conn_nolog |= (UCHAR) assoc.conn_logged;
    conn->flow_logging = (UINT16) !assoc.conn_logged;

    conn->proc_logged =
            (UINT16) fort_callout_ale_associate_flow_proc_logged(cx, conn, assoc.proc_log);

#if !defined(FORT_WIN7_COMPAT)
    if (cx->endpoint_handle != 0) {
        fort_redirect_endpoint_bind(&fort_device()->redirect, cx->endpoint_handle, conn);
    }
#endif

    return FALSE;
}

inline static BOOL fort_callout_ale_log_app_path_check(
        FORT_CONF_FLAGS conf_flags, const FORT_APP_DATA app_data)
{
    return app_data.flags.found == 0 && conf_flags.filter_enabled
            && (conf_flags.allow_all_new || conf_flags.log_app);
}

inline static BOOL fort_callout_ale_log_app_path_skipped(
        PCFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data)
{
    /* The path allowed by the flags isn't logged as a new Program: it may be found by the file.
     * Nor the unverified file's one: the file may be of a trusted publisher. */
    if (conn->file_unknown || conn->file_unverified)
        return TRUE;

    /* The Program's changed or unverified file isn't another program: the Program is alerted.
     * Nor another publisher's file under a mask: the added path would win over the mask. */
    return app_data.flags.file_changed || app_data.flags.file_unverified
            || app_data.flags.publisher_mismatch;
}

inline static void fort_callout_ale_log_app_path(PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags, FORT_APP_DATA app_data)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    if (conn->app_ignored || !fort_callout_ale_log_app_path_check(conf_flags, app_data))
        return;

    if (fort_callout_ale_log_app_path_skipped(conn, app_data))
        return;

    /* Fort Firewall's Service is logged allowed, without an alert */
    const BOOL dns_forwarder_allowed = (conn->reason == FORT_CONN_REASON_DNS_FORWARDER);

    app_data.flags.log_stat = TRUE;
    app_data.flags.log_allowed_conn = TRUE;
    app_data.flags.log_blocked_conn = TRUE;
    app_data.flags.blocked =
            !dns_forwarder_allowed && !(conf_flags.allow_all_new || conf_flags.app_allow_all);

    app_data.flags.is_new = TRUE;
    app_data.flags.found = TRUE;
    app_data.flags.alerted = !dns_forwarder_allowed;

    const FORT_APP_ENTRY app_entry = {
        .app_data = app_data,
        .path_len = conn->path.len,
    };

    if (!NT_SUCCESS(fort_conf_ref_exe_add_path(conf_ref, &app_entry, &conn->path)))
        return;

    fort_callout_ale_set_app_flags(conn, app_data);

    fort_buffer_conn_write(&fort_device()->buffer, conn, &cx->irp_info, FORT_BUFFER_CONN_WRITE_APP);
}

inline static BOOL fort_callout_ale_log_conn_check_app(
        PFORT_CONF_META_CONN conn, const FORT_APP_DATA app_data, const FORT_CONF_FLAGS conf_flags)
{
    const BOOL log_conn = app_data.flags.found == 0
            || (conn->act.blocked ? app_data.flags.log_blocked_conn
                                  : app_data.flags.log_allowed_conn);

    if (!log_conn)
        return FALSE;

    conn->act.conn_alert |= app_data.flags.alerted;

    const BOOL log_alert = (conn->act.conn_alert || !conf_flags.log_alerted_conn);

    return log_alert && !conn->act.conn_nolog;
}

FORT_API BOOL fort_callout_ale_log_conn_check(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    if (conn->ignore || conn->reason == FORT_CONN_REASON_UNKNOWN)
        return FALSE;

    /* The pending connection is shown to the user, the decided one is logged by the flags */
    if (conn->reason == FORT_CONN_REASON_ASK_PENDING)
        return TRUE;

    /* Conf */
    {
        const BOOL log_conn =
                (conn->act.blocked ? conf_flags.log_blocked_conn : conf_flags.log_allowed_conn);

        if (!log_conn)
            return FALSE;
    }

    /* App */
    {
        const FORT_APP_DATA app_data = fort_callout_ale_conf_app_data(ca, conn, conf_ref);

        return fort_callout_ale_log_conn_check_app(conn, app_data, conf_flags);
    }
}

inline static void fort_callout_ale_ask_pended(PFORT_CONF_META_CONN conn)
{
    /* Drop the connection's repeated packet or the App's one over its limit silently */
    conn->act.drop_blocked = TRUE;
    conn->act.conn_nolog = TRUE;
}

/* The inbound pending connection isn't reauthorized: its CONN is kept to be logged as blocked */
inline static BOOL fort_callout_ale_log_conn_pending_check(
        PFORT_CONF_META_CONN conn, const FORT_CONF_FLAGS conf_flags)
{
    if (!conn->inbound || !conf_flags.log_blocked_conn)
        return FALSE;

    return fort_callout_ale_log_conn_check_app(conn, conn->app.data, conf_flags);
}

static void fort_callout_ale_pend_status(
        PFORT_CONF_META_CONN conn, const NTSTATUS status, const UCHAR reason)
{
    if (status == STATUS_ALREADY_REGISTERED) {
        fort_callout_ale_ask_pended(conn);
        return;
    }

    if (!NT_SUCCESS(status)) {
        conn->reason = FORT_CONN_REASON_ASK_LIMIT;
        return; /* block (Limit | Timeout) */
    }

    conn->act.drop_blocked = TRUE;
    conn->reason = reason; /* drop (Pending) */
}

FORT_API NTSTATUS fort_callout_ale_file_request(
        PCFORT_CONF_META_CONN conn, PFORT_IRP_INFO irp_info, BOOL recheck)
{
    FORT_LOG_PROC_SIGN_HEADER header = {
        .inherited = conn->inherited,
        .app_id = conn->app.data.app_id,
        .proc.path_len = conn->real_path.len,
    };

    if (!fort_pstree_proc_file_request(&fort_device()->ps_tree, conn->process_id, &header, recheck))
        return STATUS_SUCCESS; /* already requested */

    const NTSTATUS status = fort_buffer_proc_sign_write(
            &fort_device()->buffer, irp_info, &header, &conn->real_path);

    /* Request the file again by the process's next connection */
    if (!NT_SUCCESS(status)) {
        fort_pstree_proc_file_unrequest(&fort_device()->ps_tree, conn->process_id);
        return status;
    }

    /* The connection waits for the file's check */
    fort_buffer_flush(&fort_device()->buffer, irp_info);

    return STATUS_SUCCESS;
}

/* The asked Program's file is checked too: the user's answer may allow it by the publisher */
static BOOL fort_callout_ale_file_wanted(PCFORT_CONF_META_CONN conn)
{
    /* The service checks the files itself */
    if (!conn->app_asked || conn->is_fort_service)
        return FALSE;

    return fort_device_opened();
}

static NTSTATUS fort_callout_ale_pend_try(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const BOOL log_conn)
{
    PCFORT_CONF_META_CONN conn = &cx->conn;

    if (conn->file_unknown) {
        const NTSTATUS status =
                fort_callout_ale_file_request(conn, &cx->irp_info, /*recheck=*/TRUE);
        if (!NT_SUCCESS(status))
            return status;
    } else if (fort_callout_ale_file_wanted(conn)) {
        /* Requested again by the next asked connection */
        fort_callout_ale_file_request(conn, &cx->irp_info, /*recheck=*/FALSE);
    }

    /* The reauthorization can't be pended: its re-injected packet is */
    if (conn->is_reauth)
        return STATUS_ALREADY_REGISTERED;

    return fort_pending_add_packet(&fort_device()->pending, ca, cx, log_conn);
}

static NTSTATUS fort_callout_ale_pend_add(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const BOOL log_conn)
{
    NTSTATUS status;
    int tries = 3;

    /* The file's check requested by another connection has ended meanwhile: request it again */
    do {
        status = fort_callout_ale_pend_try(ca, cx, log_conn);
    } while (status == STATUS_REQUEST_ABORTED && --tries > 0);

    return status;
}

static void fort_callout_ale_pend(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const BOOL log_conn, const UCHAR reason)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    const NTSTATUS status = fort_callout_ale_pend_add(ca, cx, log_conn);
    if (status == STATUS_RETRY) {
        conn->file_unknown = FALSE; /* the process's file is checked meanwhile */
        return;
    }

    fort_callout_ale_pend_status(conn, status, reason);
}

static void fort_callout_ale_add_pending(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    /* The check's conn_alert is for the kept CONN only */
    const UCHAR conn_alert = conn->act.conn_alert;

    const BOOL log_conn = fort_callout_ale_log_conn_pending_check(conn, conf_flags);

    fort_callout_ale_pend(ca, cx, log_conn, FORT_CONN_REASON_ASK_PENDING);

    conn->act.conn_alert = conn_alert;
}

inline static BOOL fort_callout_ale_process_flow(
        PFORT_CALLOUT_ALE_EXTRA cx, const FORT_CONF_FLAGS conf_flags)
{
    if (!conf_flags.log_stat)
        return FALSE;

    return fort_callout_ale_associate_flow(cx, &cx->conn);
}

/* By the user or the timeout: till its first reauthorization, then the allowed one by its
 * associated flow */
inline static UCHAR fort_callout_ale_ask_decision(PCFORT_CONF_META_CONN conn)
{
    const UCHAR reason =
            fort_pending_flow_reason(&fort_device()->pending, conn->flow_id, /*take=*/TRUE);
    if (reason != FORT_CONN_REASON_UNKNOWN)
        return reason;

    return fort_flow_ask_allowed(&fort_device()->stat, conn->flow_id)
            ? FORT_CONN_REASON_ASK_ALLOWED
            : FORT_CONN_REASON_ASK_BLOCKED;
}

inline static void fort_callout_ale_ask_decided(
        PFORT_CALLOUT_ALE_EXTRA cx, PCFORT_CONF_CONN_FILTER filter, const FORT_APP_DATA app_data)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    const UCHAR reason = fort_callout_ale_ask_decision(conn);

    if (reason != FORT_CONN_REASON_ASK_ALLOWED) {
        conn->reason = reason;
        return; /* block (by the user or the timeout) */
    }

    if (!fort_conf_conn_ask_allowed(filter, conn, app_data, reason))
        return; /* block (Not proxied) */

    /* The associated flow keeps the user's decision */
    conn->act.blocked = (UCHAR) fort_callout_ale_associate_flow(cx, conn); /* allow once */
}

inline static void fort_callout_ale_ask_proc_allowed(
        PFORT_CALLOUT_ALE_EXTRA cx, PCFORT_CONF_CONN_FILTER filter, const FORT_APP_DATA app_data)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    if (!fort_conf_conn_ask_allowed(filter, conn, app_data, FORT_CONN_REASON_ASK_PROC_ALLOWED))
        return; /* block (Not proxied) */

    /* block (Error) */
    conn->act.blocked = (UCHAR) fort_callout_ale_process_flow(cx, filter->conf_flags);
}

/* The connection reauthorized by its process's file check: its re-injected packet is asked, its
 * pending takes the decided flow; the inbound packet has a new flow */
inline static BOOL fort_callout_ale_ask_file_checked(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (fort_packet_injected_file_checked(ca))
        return TRUE;

    return fort_pending_flow_reason(&fort_device()->pending, conn->flow_id, /*take=*/FALSE)
            == FORT_CONN_REASON_PUBLISHER_PENDING;
}

static void fort_callout_ale_ask(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PCFORT_CONF_CONN_FILTER filter, const FORT_APP_DATA app_data)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    /* The process is allowed by the user */
    if (fort_pstree_proc_allowed(&fort_device()->ps_tree, conn->process_id)) {
        fort_callout_ale_ask_proc_allowed(cx, filter, app_data);
        return;
    }

    if (!fort_callout_ale_ask_file_checked(ca, conn)) {
        /* Decided by the user */
        if (fort_callout_ale_is_reauth(ca, conn)) {
            fort_callout_ale_ask_decided(cx, filter, app_data);
            return;
        }

        if (fort_pending_conn_pended(&fort_device()->pending, conn)) {
            fort_callout_ale_ask_pended(conn);
            return;
        }
    }

    fort_callout_ale_add_pending(ca, cx, filter->conf_flags);
}

static void fort_callout_ale_file_unknown(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PCFORT_CONF_CONN_FILTER filter, const FORT_APP_DATA app_data)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    /* Its reauthorization would be taken for a usual loopback one: only request the check */
    if (fort_conf_conn_redirect_lost_blocked(filter, conn, app_data)) {
        fort_callout_ale_file_request(conn, &cx->irp_info, /*recheck=*/TRUE);
        return;
    }

    /* Ask the user, while the process's file is checked */
    if (conn->ask_to_connect) {
        fort_callout_ale_ask(ca, cx, filter, app_data);
        return;
    }

    /* Wait silently for the check: the file may change its Program */
    fort_callout_ale_pend(ca, cx, /*log_conn=*/FALSE, FORT_CONN_REASON_PUBLISHER_PENDING);
}

/* The connection decided by its App: FALSE, when it's failed or waits for its process's file */
static BOOL fort_callout_ale_decide_app_data(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, PCFORT_CONF_CONN_FILTER filter)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    const FORT_APP_DATA app_data = conn->app.data;

    if (!conn->act.blocked) {

        if (fort_callout_ale_process_flow(cx, filter->conf_flags)) {
            conn->act.blocked = TRUE; /* block (Error) */
            return FALSE;
        }

        /* The allowed one, e.g. reauthorized by its process's file check, keeps no decision for
         * its later reauthorizations */
        fort_pending_flow_reason(&fort_device()->pending, conn->flow_id, /*take=*/TRUE);
    } else if (conn->file_unknown) {
        /* The path isn't logged as a new Program: it may be found by the file */
        fort_callout_ale_file_unknown(ca, cx, filter, app_data);
        return FALSE;
    } else if (conn->ask_to_connect) {
        fort_callout_ale_ask(ca, cx, filter, app_data); /* the file is known */
    }

    return TRUE;
}

static void fort_callout_ale_check_app_data(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    const FORT_APP_DATA app_data = cx->conn.app.data;

    if (fort_callout_ale_decide_app_data(ca, cx, filter)) {
        fort_callout_ale_log_app_path(cx, conf_ref, filter->conf_flags, app_data);
    }
}

/* The Program is found by the path till its process's file is checked: not inlined to keep the
 * connection's copy off the classify's stack */
static DECLSPEC_NOINLINE void fort_callout_ale_check_app_file_unknown(PCFORT_CALLOUT_ARG ca,
        PFORT_CALLOUT_ALE_EXTRA cx, PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    /* The filter's state before the Program's check */
    const FORT_CONF_META_CONN conn_filtered = *conn;

    fort_conf_conn_app_allowed(filter, conn, conn->app.data);

    fort_callout_ale_check_app_data(ca, cx, conf_ref, filter);

    if (conn->file_unknown)
        return; /* allowed by the flags, pended or asked till the file's check */

    /* The process's file is checked meanwhile: find the Program by it and check it again */
    *conn = conn_filtered;
    conn->file_unknown = FALSE;

    fort_callout_ale_conf_app_file(conn, conf_ref);

    fort_conf_conn_app_allowed(filter, conn, conn->app.data);

    fort_callout_ale_check_app_data(ca, cx, conf_ref, filter);
}

/* The reauthorization can't wait for the process's file never checked: it's decided by the path's
 * Program, as without the file's check, and requests the check for the process's next connection.
 * The path isn't logged as a new Program: it may be found by the file. */
static void fort_callout_ale_check_app_file_unanswered(
        PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx, PCFORT_CONF_CONN_FILTER filter)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    fort_callout_ale_file_request(conn, &cx->irp_info, /*recheck=*/FALSE);

    conn->file_unknown = FALSE;

    fort_conf_conn_app_allowed(filter, conn, conn->app.data);

    fort_callout_ale_decide_app_data(ca, cx, filter);
}

inline static void fort_callout_ale_check_app(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    PCFORT_CONF_META_CONN conn = &cx->conn;

    if (!conn->file_unknown) {
        fort_callout_ale_check_app_data(ca, cx, conf_ref, filter);
    } else if (conn->is_reauth) {
        fort_callout_ale_check_app_file_unanswered(ca, cx, filter);
    } else {
        fort_callout_ale_check_app_file_unknown(ca, cx, conf_ref, filter);
    }
}

static void fort_callout_ale_check_lan_file(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    if (!fort_callout_proxy_lan_file_waited(conn, filter))
        return;

    conn->act.blocked = TRUE;

    fort_callout_ale_pend(ca, cx, /*log_conn=*/FALSE, FORT_CONN_REASON_PUBLISHER_PENDING);

    if (conn->file_unknown)
        return;

    /* The process's file is checked meanwhile */
    conn->act.blocked = FALSE;

    fort_callout_ale_conf_app_file(conn, conf_ref);

    fort_conf_conn_proxy_blocked(filter, conn, conn->app.data);
}

/* The outbound loopback is decided as without the proxies, unless its App's proxy filters it */
inline static BOOL fort_callout_ale_loopback_unfiltered(PCFORT_CALLOUT_ARG ca,
        PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    if (!conn->loopback_app_decided)
        return FALSE;

    const FORT_APP_DATA app_data = fort_callout_ale_conf_app_data(ca, conn, conf_ref);

    return fort_conf_conn_loopback_unfiltered(filter, conn, app_data);
}

static BOOL fort_callout_ale_host_ip_included(
        void *ctx, PCFORT_CONF_META_CONN conn, PCFORT_CONF_RULE_FILTER_HOST host)
{
    return fort_host_ips_filter_included(ctx, conn, host);
}

static BOOL fort_callout_ale_zones_ip_included(
        void *ctx, PCFORT_CONF_META_CONN conn, UCHAR *zone_id, UINT32 zones_mask)
{
    return fort_devconf_zones_ip_included(ctx, conn, zone_id, zones_mask);
}

static BOOL fort_callout_ale_zones_conn_filtered(
        void *ctx, PCFORT_CONF_META_CONN conn, PFORT_CONF_ZONES_CONN_FILTERED_OPT opt)
{
    return fort_devconf_zones_conn_filtered(ctx, conn, opt);
}

static BOOL fort_callout_ale_app_rule_conn_filtered(
        void *ctx, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    return fort_devconf_app_rule_conn_filtered(ctx, conn, rule);
}

static BOOL fort_callout_ale_rules_glob_conn_filtered(
        void *ctx, PFORT_CONF_META_CONN conn, BOOL is_post)
{
    return fort_devconf_rules_glob_conn_filtered(ctx, conn, is_post);
}

static BOOL fort_callout_ale_groups_mask_blocked(void *ctx, UINT32 groups_mask)
{
    return fort_devconf_groups_mask_blocked(ctx, groups_mask);
}

static BOOL fort_callout_ale_groups_rules_conn_filtered(
        void *ctx, PFORT_CONF_META_CONN conn, UINT32 groups_mask)
{
    return fort_devconf_groups_rules_conn_filtered(ctx, conn, groups_mask);
}

static const FORT_CONF_CONN_FILTER_FUNCS fort_callout_ale_filter_funcs = {
    .zones_ip_included = &fort_callout_ale_zones_ip_included,
    .zones_conn_filtered = &fort_callout_ale_zones_conn_filtered,
    .app_rule_conn_filtered = &fort_callout_ale_app_rule_conn_filtered,
    .rules_glob_conn_filtered = &fort_callout_ale_rules_glob_conn_filtered,
    .groups_mask_blocked = &fort_callout_ale_groups_mask_blocked,
    .groups_rules_conn_filtered = &fort_callout_ale_groups_rules_conn_filtered,
};

FORT_API FORT_CONF_CONN_FILTER fort_callout_ale_conn_filter(
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    const FORT_CONF_CONN_FILTER filter = {
        .conf_flags = conf_flags,
        .conf = &conf_ref->conf,
        .funcs = &fort_callout_ale_filter_funcs,
        .ctx = &fort_device()->conf,
    };

    return filter;
}

/* Without the pending and logging: TRUE, when decided by the App; the App found till its process's
 * file is checked is decided with the file's pending by fort_callout_ale_check_app() */
FORT_API BOOL fort_callout_ale_conn_decide(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn,
        PFORT_CONF_REF conf_ref, PCFORT_CONF_CONN_FILTER filter)
{
    if (fort_callout_ale_loopback_unfiltered(ca, conn, conf_ref, filter))
        return FALSE;

    PFORT_HOST_IPS host_ips = &fort_device()->host_ips;

    conn->host_zones_mask = fort_host_ips_zones_mask(host_ips, conn);
    conn->host_ip_included = &fort_callout_ale_host_ip_included;
    conn->host_ip_ctx = host_ips;

    conn->country = fort_devconf_country_find(&fort_device()->conf, conn);

    if (fort_conf_conn_flags_filtered(filter, conn)) {
        fort_callout_proxy_check_lan(ca, conn, conf_ref, filter);
        return FALSE;
    }

    const FORT_APP_DATA app_data = fort_callout_ale_conf_app_data(ca, conn, conf_ref);

    if (!conn->file_unknown) {
        fort_conf_conn_app_allowed(filter, conn, app_data);
    }

    return TRUE;
}

inline static void fort_callout_ale_classify_block(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (conn->act.drop_blocked) {
        fort_callout_classify_drop(ca->classifyOut);
    } else {
        fort_callout_classify_block(ca->classifyOut);
    }
}

inline static void fort_callout_ale_classify_permit(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (conn->act.permit_hard) {
        fort_callout_classify_permit_hard(ca->classifyOut);
    } else {
        fort_callout_classify_permit(ca->filter, ca->classifyOut);
    }
}

inline static void fort_callout_ale_classify_action(
        PCFORT_CALLOUT_ARG ca, PCFORT_CONF_META_CONN conn)
{
    if (conn->ignore) {
        /* Continue the search */
        fort_callout_classify_continue(ca->classifyOut);
    } else if (conn->act.blocked) {
        /* Block the connection */
        fort_callout_ale_classify_block(ca, conn);
    } else {
        /* Allow the connection */
        fort_callout_ale_classify_permit(ca, conn);
    }
}

inline static void fort_callout_ale_classify_boot_action(
        PCFORT_CALLOUT_ARG ca, PFORT_DEVICE_CONF device_conf)
{
    FWPS_CLASSIFY_OUT0 *classifyOut = ca->classifyOut;

    const BOOL isBootFilter = fort_device_flag(device_conf, FORT_DEVICE_BOOT_FILTER) != 0;
    if (isBootFilter) {
        /* Block the connection */
        fort_callout_classify_block(classifyOut);
    } else {
        /* Continue the search */
        fort_callout_classify_continue(classifyOut);
    }
}

inline static void fort_callout_ale_log_conn_pending_unlogged(PCFORT_CONF_META_CONN conn)
{
    /* The not logged pending connection isn't shown to the user: block it by the worker */
    if (fort_pending_conn_unlogged(&fort_device()->pending, conn)) {
        fort_worker_queue(&fort_device()->worker, FORT_WORKER_PENDING);
    }
}

inline static void fort_callout_ale_log_conn(PFORT_CALLOUT_ALE_EXTRA cx)
{
    PCFORT_CONF_META_CONN conn = &cx->conn;

    const NTSTATUS status = fort_buffer_conn_write(
            &fort_device()->buffer, conn, &cx->irp_info, FORT_BUFFER_CONN_WRITE_CONN);

    if (NT_SUCCESS(status))
        return;

    if (conn->flow_logging) {
        /* Log the flow's connection by its next reauthorization */
        fort_flow_conn_unlog(&fort_device()->stat, conn->flow_id);
    } else if (conn->reason == FORT_CONN_REASON_ASK_PENDING) {
        fort_callout_ale_log_conn_pending_unlogged(conn);
    }
}

inline static void fort_callout_ale_reauth_blocked(PCFORT_CONF_META_CONN conn)
{
    if (conn->is_reauth && conn->act.blocked) {
        fort_flow_reauth_blocked(&fort_device()->stat, conn->flow_id);
    }
}

inline static void fort_callout_ale_check_conf(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_CONF_REF conf_ref, const FORT_CONF_FLAGS conf_flags)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    fort_callout_ale_fill_meta_sender(ca, cx);

    const FORT_CONF_CONN_FILTER filter = fort_callout_ale_conn_filter(conf_ref, conf_flags);

    if (fort_callout_ale_conn_decide(ca, conn, conf_ref, &filter)) {
        fort_callout_ale_check_app(ca, cx, conf_ref, &filter);
    } else {
        fort_callout_ale_check_lan_file(ca, cx, conf_ref, &filter);
    }

    if (fort_conf_conn_relay_kept(conn)) {
        fort_callout_ale_classify_permit(ca, conn);
        return;
    }

    fort_callout_ale_reauth_blocked(conn);

    /* Log the connection */
    const BOOL log_conn = fort_callout_ale_log_conn_check(ca, conn, conf_ref, conf_flags);

    /* The allowed flow's CONN, not logged by the flags, is logged for the Activity only */
    conn->activity_only = !log_conn && conn->flow_logging;

    if (log_conn || conn->activity_only) {
        fort_callout_ale_log_conn(cx);
    }

    fort_callout_ale_classify_action(ca, conn);
}

inline static PFORT_CONF_REF fort_callout_ale_conf_ref_take(PFORT_DEVICE_CONF device_conf)
{
    const BOOL ps_enumerated = fort_device_flag(device_conf, FORT_DEVICE_PS_ENUMERATED) != 0;

    return ps_enumerated ? fort_conf_ref_take(device_conf) : NULL;
}

/* Completes the log's read request filled by the Conf's check */
inline static void fort_callout_ale_conf_ref_put(
        PFORT_CALLOUT_ALE_EXTRA cx, PFORT_DEVICE_CONF device_conf, PFORT_CONF_REF conf_ref)
{
    fort_conf_ref_put(device_conf, conf_ref);

    fort_buffer_irp_complete(&cx->irp_info, STATUS_SUCCESS);
}

/* The DNS Forwarder's query is allowed without the Conf: its App is found to log it only */
inline static void fort_callout_ale_log_dns_query(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_DEVICE_CONF device_conf, const FORT_CONF_FLAGS conf_flags)
{
    PFORT_CONF_META_CONN conn = &cx->conn;

    if (!fort_conf_conn_dns_query_logged(conn, conf_flags))
        return;

    PFORT_CONF_REF conf_ref = fort_callout_ale_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    if (fort_callout_ale_log_conn_check(ca, conn, conf_ref, conf_flags)) {
        fort_callout_ale_log_conn(cx);
    }

    fort_callout_ale_conf_ref_put(cx, device_conf, conf_ref);
}

inline static void fort_callout_ale_by_conf(PCFORT_CALLOUT_ARG ca, PFORT_CALLOUT_ALE_EXTRA cx,
        PFORT_DEVICE_CONF device_conf, const FORT_CONF_FLAGS conf_flags)
{
    PFORT_CONF_REF conf_ref = fort_callout_ale_conf_ref_take(device_conf);

    if (conf_ref == NULL) {
        fort_callout_ale_classify_boot_action(ca, device_conf);
        return;
    }

    fort_callout_ale_check_conf(ca, cx, conf_ref, conf_flags);

    fort_callout_ale_conf_ref_put(cx, device_conf, conf_ref);
}

FORT_API void fort_callout_ale_conn_free(PFORT_CONF_META_CONN conn)
{
    /* Free the allocated path */
    fort_path_buffer_free(&conn->path_buf);

    /* Release the process's names */
    fort_psname_put(&fort_device()->ps_names, conn->ps_name);
    fort_psname_put(&fort_device()->ps_names, conn->image_name);
}

FORT_API UINT32 fort_callout_ale_classify_flags(PCFORT_CALLOUT_ARG ca)
{
    return ca->inFixedValues->incomingValue[ca->fi->flags].value.uint32;
}

static void fort_callout_ale_fill_meta(PCFORT_CALLOUT_ARG ca, PFORT_CONF_META_CONN conn)
{
    fort_callout_fill_meta_port(ca, ca->fi->remotePort, &conn->remote_port);
    fort_callout_fill_meta_ip(ca, ca->fi->remoteIp, &conn->remote_ip);

    fort_callout_ale_fill_meta_conn_proc(ca, conn);
    fort_callout_ale_fill_meta_conn(ca, conn);
}

static void fort_callout_ale_classify_conn(PFORT_CALLOUT_ARG ca)
{
    FORT_CHECK_STACK(FORT_CALLOUT_ALE_CLASSIFY);

    const UINT32 classify_flags = fort_callout_ale_classify_flags(ca);

    FORT_CALLOUT_ALE_EXTRA cx = {
        .conn = {
            .inbound = ca->inbound,
            .isIPv6 = ca->isIPv6,
            .flow_ip6 = ca->isIPv6,
            .is_loopback = (classify_flags & FWP_CONDITION_FLAG_IS_LOOPBACK) != 0,
            .is_reauth = (classify_flags & FWP_CONDITION_FLAG_IS_REAUTHORIZE) != 0,
        },
    };

    PFORT_CONF_META_CONN conn = &cx.conn;

    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;
    const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(device_conf);

    const BOOL filter_loopback = fort_device_flag(device_conf, FORT_DEVICE_FILTER_LOOPBACK) != 0;

    if (conf_flags.proxy_enabled) {
        cx.relay_ports = fort_device_relay_ports(device_conf);
    }

    fort_callout_ale_fill_meta(ca, conn);
    fort_callout_proxy_fill_meta(ca, &cx, conf_flags);

    if (fort_conf_conn_local_allowed(conn, conf_flags, cx.relay_ports, filter_loopback)) {
        fort_callout_ale_log_dns_query(ca, &cx, device_conf, conf_flags);
        fort_callout_ale_classify_permit(ca, conn);
    } else {
        fort_callout_ale_by_conf(ca, &cx, device_conf, conf_flags);
    }

    fort_callout_ale_conn_free(conn);
}

typedef struct fort_callout_ale_layer
{
    UCHAR inbound : 1;
    UCHAR isIPv6 : 1;

    FORT_CALLOUT_FIELD_INDEX fi;
} FORT_CALLOUT_ALE_LAYER, *PFORT_CALLOUT_ALE_LAYER;

typedef const FORT_CALLOUT_ALE_LAYER *PCFORT_CALLOUT_ALE_LAYER;

static const FORT_CALLOUT_ALE_LAYER g_aleConnectV4 = {
    .inbound = FALSE,
    .isIPv6 = FALSE,
    .fi = {
        .flags = FWPS_FIELD_ALE_AUTH_CONNECT_V4_FLAGS,
        .localIp = FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_LOCAL_ADDRESS,
        .remoteIp = FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_REMOTE_ADDRESS,
        .localPort = FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_LOCAL_PORT,
        .remotePort = FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_REMOTE_PORT,
        .ipProto = FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_PROTOCOL,
        .profileId = FWPS_FIELD_ALE_AUTH_CONNECT_V4_ORIGINAL_PROFILE_ID,
    },
};

static const FORT_CALLOUT_ALE_LAYER g_aleConnectV6 = {
    .inbound = FALSE,
    .isIPv6 = TRUE,
    .fi = {
        .flags = FWPS_FIELD_ALE_AUTH_CONNECT_V6_FLAGS,
        .localIp = FWPS_FIELD_ALE_AUTH_CONNECT_V6_IP_LOCAL_ADDRESS,
        .remoteIp = FWPS_FIELD_ALE_AUTH_CONNECT_V6_IP_REMOTE_ADDRESS,
        .localPort = FWPS_FIELD_ALE_AUTH_CONNECT_V6_IP_LOCAL_PORT,
        .remotePort = FWPS_FIELD_ALE_AUTH_CONNECT_V6_IP_REMOTE_PORT,
        .ipProto = FWPS_FIELD_ALE_AUTH_CONNECT_V6_IP_PROTOCOL,
        .profileId = FWPS_FIELD_ALE_AUTH_CONNECT_V6_ORIGINAL_PROFILE_ID,
    },
};

static const FORT_CALLOUT_ALE_LAYER g_aleAcceptV4 = {
    .inbound = TRUE,
    .isIPv6 = FALSE,
    .fi = {
        .flags = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_FLAGS,
        .localIp = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_IP_LOCAL_ADDRESS,
        .remoteIp = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_IP_REMOTE_ADDRESS,
        .localPort = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_IP_LOCAL_PORT,
        .remotePort = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_IP_REMOTE_PORT,
        .ipProto = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_IP_PROTOCOL,
        .profileId = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V4_ORIGINAL_PROFILE_ID,
    },
};

static const FORT_CALLOUT_ALE_LAYER g_aleAcceptV6 = {
    .inbound = TRUE,
    .isIPv6 = TRUE,
    .fi = {
        .flags = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_FLAGS,
        .localIp = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_IP_LOCAL_ADDRESS,
        .remoteIp = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_IP_REMOTE_ADDRESS,
        .localPort = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_IP_LOCAL_PORT,
        .remotePort = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_IP_REMOTE_PORT,
        .ipProto = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_IP_PROTOCOL,
        .profileId = FWPS_FIELD_ALE_AUTH_RECV_ACCEPT_V6_ORIGINAL_PROFILE_ID,
    },
};

inline static PCFORT_CALLOUT_ALE_LAYER fort_callout_ale_layer(UINT16 layerId)
{
    switch (layerId) {
    case FWPS_LAYER_ALE_AUTH_CONNECT_V4:
        return &g_aleConnectV4;
    case FWPS_LAYER_ALE_AUTH_CONNECT_V6:
        return &g_aleConnectV6;
    case FWPS_LAYER_ALE_AUTH_RECV_ACCEPT_V4:
        return &g_aleAcceptV4;
    default:
        return &g_aleAcceptV6;
    }
}

// @CodeScene(disable:"Excess Number of Function Arguments")
FORT_API void NTAPI fort_callout_ale_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, PVOID layerData,
        const FWPS_FILTER0 *filter, UINT64 flowContext, FWPS_CLASSIFY_OUT0 *classifyOut)
{
    PCFORT_CALLOUT_ALE_LAYER layer = fort_callout_ale_layer(inFixedValues->layerId);

    FORT_CALLOUT_ARG ca = {
        .fi = &layer->fi,
        .inFixedValues = inFixedValues,
        .inMetaValues = inMetaValues,
        .netBufList = layerData,
        .filter = filter,
        .classifyOut = classifyOut,
        .flowContext = flowContext,
        .inbound = layer->inbound,
        .isIPv6 = layer->isIPv6,
    };

    fort_callout_ale_classify_conn(&ca);
}
