/* Fort Firewall Process's Image File */

#include "fortps_file.h"

#include "fortbuf.h"
#include "fortcnf_conf.h"
#include "fortcout_ale.h"
#include "fortdev.h"

#define FORT_PSFILE_POOL_TAG 'FwfF'

#define FORT_PSFILE_USN_BUFFER_SIZE (sizeof(USN_RECORD_V3) + MAX_PATH * sizeof(WCHAR))

static void fort_psfile_get_id(PFILE_OBJECT fileObject, PFORT_PSFILE file)
{
    FILE_INTERNAL_INFORMATION info;
    ULONG len;

    const NTSTATUS status =
            IoQueryFileInformation(fileObject, FileInternalInformation, sizeof(info), &info, &len);

    if (NT_SUCCESS(status)) {
        file->file_id = info.IndexNumber.QuadPart;
    }
}

static void fort_psfile_get_volume_serial(PFILE_OBJECT fileObject, PFORT_PSFILE file)
{
    struct
    {
        FILE_FS_VOLUME_INFORMATION info;
        WCHAR label[MAXIMUM_VOLUME_LABEL_LENGTH / sizeof(WCHAR)];
    } buf;
    ULONG len;

    const NTSTATUS status =
            IoQueryVolumeInformation(fileObject, FileFsVolumeInformation, sizeof(buf), &buf, &len);

    if (NT_SUCCESS(status)) {
        file->volume_serial = buf.info.VolumeSerialNumber;
    }
}

static NTSTATUS fort_psfile_fsctl_completed(PDEVICE_OBJECT device, PIRP irp, PVOID context)
{
    UNUSED(device);
    UNUSED(irp);

    KeSetEvent((PKEVENT) context, IO_NO_INCREMENT, FALSE);

    return STATUS_MORE_PROCESSING_REQUIRED;
}

/* The file object isn't opened by a handle, so send the METHOD_NEITHER FSCTL by an own IRP */
static NTSTATUS fort_psfile_fsctl(
        PFILE_OBJECT fileObject, ULONG fsControlCode, PVOID outBuffer, ULONG outBufferLength)
{
    PDEVICE_OBJECT device = IoGetRelatedDeviceObject(fileObject);

    PIRP irp = IoAllocateIrp(device->StackSize, FALSE);
    if (irp == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    irp->RequestorMode = KernelMode;
    irp->UserBuffer = outBuffer;
    irp->Tail.Overlay.Thread = PsGetCurrentThread();
    irp->Tail.Overlay.OriginalFileObject = fileObject;

    PIO_STACK_LOCATION irpSp = IoGetNextIrpStackLocation(irp);
    irpSp->MajorFunction = IRP_MJ_FILE_SYSTEM_CONTROL;
    irpSp->MinorFunction = IRP_MN_USER_FS_REQUEST;
    irpSp->FileObject = fileObject;
    irpSp->Parameters.FileSystemControl.OutputBufferLength = outBufferLength;
    irpSp->Parameters.FileSystemControl.FsControlCode = fsControlCode;

    KEVENT event;
    KeInitializeEvent(&event, NotificationEvent, FALSE);

    IoSetCompletionRoutine(irp, fort_psfile_fsctl_completed, &event, TRUE, TRUE, TRUE);

    if (IoCallDriver(device, irp) == STATUS_PENDING) {
        KeWaitForSingleObject(&event, Executive, KernelMode, FALSE, NULL);
    }

    const NTSTATUS status = irp->IoStatus.Status;

    IoFreeIrp(irp);

    return status;
}

inline static INT64 fort_psfile_usn_record_usn(PVOID buffer)
{
    const USN_RECORD_COMMON_HEADER *header = buffer;

    switch (header->MajorVersion) {
    case 2:
        return ((const USN_RECORD_V2 *) buffer)->Usn;
    case 3:
        return ((const USN_RECORD_V3 *) buffer)->Usn;
    default:
        return 0;
    }
}

static void fort_psfile_get_usn(PFILE_OBJECT fileObject, PFORT_PSFILE file)
{
    PVOID buffer = fort_mem_alloc(FORT_PSFILE_USN_BUFFER_SIZE, FORT_PSFILE_POOL_TAG);
    if (buffer == NULL)
        return;

    const NTSTATUS status = fort_psfile_fsctl(
            fileObject, FSCTL_READ_FILE_USN_DATA, buffer, FORT_PSFILE_USN_BUFFER_SIZE);

    if (NT_SUCCESS(status)) {
        file->usn = fort_psfile_usn_record_usn(buffer);
    }

    fort_mem_free(buffer, FORT_PSFILE_POOL_TAG);
}

static void fort_psfile_get_writable(PFILE_OBJECT fileObject, PFORT_PSFILE file)
{
    PSECTION_OBJECT_POINTERS sectionPointer = fileObject->SectionObjectPointer;

    file->writable =
            (sectionPointer != NULL && MmDoesFileHaveUserWritableReferences(sectionPointer) != 0);
}

FORT_API void fort_psfile_get(PFILE_OBJECT fileObject, PFORT_PSFILE file)
{
    RtlZeroMemory(file, sizeof(FORT_PSFILE));

    fort_psfile_get_id(fileObject, file);
    fort_psfile_get_volume_serial(fileObject, file);
    fort_psfile_get_usn(fileObject, file);
    fort_psfile_get_writable(fileObject, file);
}

/* Called under the lock with the process's node or NULL */
typedef BOOL FORT_PSTREE_PROC_FILE_FUNC(PFORT_PSNODE proc, void *arg);

static BOOL fort_pstree_proc_file_call(
        PFORT_PSTREE ps_tree, DWORD processId, FORT_PSTREE_PROC_FILE_FUNC *func, void *arg)
{
    BOOL res;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);

    PFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, processId);

    res = func(proc, arg);

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return res;
}

typedef struct fort_psfile_checked_arg
{
    BOOL any_app; /* checked for any Program */
    UINT32 app_id;
    PFORT_APP_FILE app_file;
} FORT_PSFILE_CHECKED_ARG, *PFORT_PSFILE_CHECKED_ARG;

typedef const FORT_PSFILE_CHECKED_ARG *PCFORT_PSFILE_CHECKED_ARG;

static BOOL fort_pstree_proc_file_checked_app(PCFORT_PSNODE proc, PCFORT_PSFILE_CHECKED_ARG ca)
{
    switch (proc->file_state) {
    case FORT_PSNODE_FILE_CHECKED:
        return ca->any_app || proc->file_app_id == ca->app_id;
    case FORT_PSNODE_FILE_RECHECKING:
        return ca->any_app;
    default:
        return FALSE;
    }
}

static BOOL fort_pstree_proc_file_checked_func(PFORT_PSNODE proc, void *arg)
{
    if (proc == NULL)
        return TRUE;

    PCFORT_PSFILE_CHECKED_ARG ca = arg;

    if (!fort_pstree_proc_file_checked_app(proc, ca))
        return FALSE;

    if (ca->app_file != NULL) {
        *ca->app_file = proc->app_file;
    }

    return TRUE;
}

FORT_API BOOL fort_pstree_proc_file_checked(
        PFORT_PSTREE ps_tree, DWORD processId, UINT32 app_id, PFORT_APP_FILE app_file)
{
    FORT_PSFILE_CHECKED_ARG ca = {
        .app_id = app_id,
        .app_file = app_file,
    };

    return fort_pstree_proc_file_call(ps_tree, processId, &fort_pstree_proc_file_checked_func, &ca);
}

FORT_API BOOL fort_pstree_proc_file_answered(
        PFORT_PSTREE ps_tree, DWORD processId, PFORT_APP_FILE app_file)
{
    FORT_PSFILE_CHECKED_ARG ca = {
        .any_app = TRUE,
        .app_file = app_file,
    };

    return fort_pstree_proc_file_call(ps_tree, processId, &fort_pstree_proc_file_checked_func, &ca);
}

typedef struct fort_psfile_request_arg
{
    BOOL recheck; /* request the file checked for another Program again */
    PFORT_LOG_PROC_SIGN_HEADER header;
} FORT_PSFILE_REQUEST_ARG, *PFORT_PSFILE_REQUEST_ARG;

typedef const FORT_PSFILE_REQUEST_ARG *PCFORT_PSFILE_REQUEST_ARG;

/* Returns the node's state after the request, or 0, when the request isn't needed */
static UCHAR fort_pstree_proc_file_request_state(PCFORT_PSNODE proc, PCFORT_PSFILE_REQUEST_ARG ra)
{
    switch (proc->file_state) {
    case FORT_PSNODE_FILE_UNCHECKED:
        return FORT_PSNODE_FILE_CHECKING;
    case FORT_PSNODE_FILE_CHECKED:
        /* Checked meanwhile for the Program */
        if (!ra->recheck || proc->file_app_id == ra->header->app_id)
            return 0;

        return FORT_PSNODE_FILE_RECHECKING;
    default:
        return 0; /* already requested */
    }
}

static BOOL fort_pstree_proc_file_request_func(PFORT_PSNODE proc, void *arg)
{
    /* The exited process's check would be kept by the service */
    if (proc == NULL || (proc->ps_opt.flags & FORT_PSNODE_CLOSED) != 0)
        return FALSE;

    PCFORT_PSFILE_REQUEST_ARG ra = arg;

    const UCHAR file_state = fort_pstree_proc_file_request_state(proc, ra);
    if (file_state == 0)
        return FALSE;

    proc->file_state = file_state;

    PFORT_LOG_PROC_SIGN_HEADER header = ra->header;
    header->create_time = proc->create_time;
    header->proc.process_id = proc->process_id;
    header->file = proc->file;

    return TRUE;
}

FORT_API BOOL fort_pstree_proc_file_request(
        PFORT_PSTREE ps_tree, DWORD processId, PFORT_LOG_PROC_SIGN_HEADER header, BOOL recheck)
{
    FORT_PSFILE_REQUEST_ARG ra = {
        .recheck = recheck,
        .header = header,
    };

    return fort_pstree_proc_file_call(ps_tree, processId, &fort_pstree_proc_file_request_func, &ra);
}

static BOOL fort_pstree_proc_file_requested_func(PFORT_PSNODE proc, void *arg)
{
    UNUSED(arg);

    if (proc == NULL)
        return FALSE;

    return proc->file_state == FORT_PSNODE_FILE_CHECKING
            || proc->file_state == FORT_PSNODE_FILE_RECHECKING;
}

FORT_API BOOL fort_pstree_proc_file_requested(PFORT_PSTREE ps_tree, DWORD processId)
{
    return fort_pstree_proc_file_call(
            ps_tree, processId, &fort_pstree_proc_file_requested_func, NULL);
}

static BOOL fort_pstree_proc_file_unrequest_func(PFORT_PSNODE proc, void *arg)
{
    UNUSED(arg);

    if (proc == NULL)
        return FALSE;

    switch (proc->file_state) {
    case FORT_PSNODE_FILE_CHECKING:
        proc->file_state = FORT_PSNODE_FILE_UNCHECKED;
        break;
    case FORT_PSNODE_FILE_RECHECKING:
        proc->file_state = FORT_PSNODE_FILE_CHECKED;
        break;
    }

    return FALSE;
}

FORT_API void fort_pstree_proc_file_unrequest(PFORT_PSTREE ps_tree, DWORD processId)
{
    fort_pstree_proc_file_call(ps_tree, processId, &fort_pstree_proc_file_unrequest_func, NULL);
}

static BOOL fort_pstree_proc_file_set_locked(PFORT_PSTREE ps_tree, PCFORT_PROC_PUBLISHER proc_pub)
{
    PFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, proc_pub->process_id);

    /* The process ID is reused by another process */
    if (proc == NULL || proc->create_time != proc_pub->create_time)
        return FALSE;

    proc->app_file = proc_pub->app_file;
    proc->file_app_id = proc_pub->app_id;
    proc->file_state = FORT_PSNODE_FILE_CHECKED;

    return TRUE;
}

FORT_API UINT32 fort_pstree_procs_file_set(
        PFORT_PSTREE ps_tree, PFORT_PROC_PUBLISHER procs, UINT32 count)
{
    UINT32 set_count = 0;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);

    for (UINT32 i = 0; i < count; ++i) {
        if (fort_pstree_proc_file_set_locked(ps_tree, &procs[i])) {
            procs[set_count++] = procs[i];
        }
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return set_count;
}

/* The connect's redirect can't wait for the file of a publisher's mask with another proxy, than
 * the unknown Apps' one */
inline static BOOL fort_psfile_mask_proxied(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
#if defined(FORT_WIN7_COMPAT)
    UNUSED(conf);
    UNUSED(path);

    return FALSE; /* no redirect */
#else
    if (!conf->proxy_apps || !fort_device_conf_flags(&fort_device()->conf).proxy_enabled)
        return FALSE;

    return fort_conf_app_publisher_proxy_differs(conf, path, /*direct=*/FALSE);
#endif
}

static BOOL fort_psfile_start_needed(PFORT_CONF_META_CONN conn, PFORT_CONF_REF conf_ref)
{
    /* Found as by the process's connection */
    const FORT_APP_DATA app_data =
            fort_callout_ale_conf_path_app_data(conn, /*metaPath=*/NULL, conf_ref);

    if (!conn->file_unknown)
        return FALSE;

    PCFORT_CONF conf = &conf_ref->conf;

    if (!app_data.flags.found) {
        return fort_psfile_mask_proxied(conf, &conn->path);
    }

    /* The files of the masks and of the inherited names are checked by the connections only */
    return !conn->inherited && fort_conf_exe_find(conf, conf_ref, &conn->path).data.flags.found;
}

static void fort_psfile_start_conf_request(UINT32 process_id, PFORT_CONF_REF conf_ref)
{
    FORT_CONF_META_CONN conn = { 0 };

    fort_callout_ale_set_conn_proc(&conn, process_id);

    conn.image_name = fort_pstree_get_proc_image_name(&fort_device()->ps_tree, process_id);
    if (conn.image_name == NULL)
        return;

    if (fort_psfile_start_needed(&conn, conf_ref)) {
        FORT_IRP_INFO irp_info = { .irp = NULL };

        /* On error it's requested again by the process's first connection */
        fort_callout_ale_file_request(&conn, &irp_info, /*recheck=*/FALSE);

        fort_buffer_irp_complete(&irp_info, STATUS_SUCCESS);
    }

    fort_callout_ale_conn_free(&conn);
}

FORT_API void fort_pstree_proc_start_file_request(UINT32 process_id)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    if (conf_ref->conf.file_checks) {
        fort_psfile_start_conf_request(process_id, conf_ref);
    }

    fort_conf_ref_put(device_conf, conf_ref);
}
