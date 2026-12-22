/* Fort Firewall Process Tree */

#include "fortps.h"

#include "fortcb.h"
#include "fortcnf_conf.h"
#include "fortdbg.h"
#include "fortdev.h"
#include "fortps_file.h"
#include "forttrace.h"
#include "fortutl.h"

#define FORT_PSTREE_POOL_TAG 'PwfF'

#define FORT_PSTREE_NAME_LEN_MAX      120
#define FORT_PSTREE_NAME_LEN_MAX_SIZE (FORT_PSTREE_NAME_LEN_MAX * sizeof(WCHAR))

typedef struct _SYSTEM_PROCESSES
{
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    ULONG Reserved1[6];
    LARGE_INTEGER CreateTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER KernelTime;
    UNICODE_STRING ImageName;
    KPRIORITY BasePriority;
    SIZE_T ProcessId;
    SIZE_T ParentProcessId;
    ULONG HandleCount;
    ULONG SessionId;
} SYSTEM_PROCESSES, *PSYSTEM_PROCESSES;

#if !defined(SystemProcessInformation)
#    define SystemProcessInformation 5
#endif

#if defined(FORT_DRIVER)

NTSTATUS NTAPI ZwQuerySystemInformation(ULONG systemInformationClass, PVOID systemInformation,
        ULONG systemInformationLength, PULONG returnLength);

NTSTATUS NTAPI ZwQueryInformationProcess(HANDLE processHandle, ULONG processInformationClass,
        PVOID processInformation, ULONG processInformationLength, PULONG returnLength);

#    if defined(FORT_WIN7_COMPAT)

typedef enum _PSCREATEPROCESSNOTIFYTYPE {
    PsCreateProcessNotifySubsystems
} PSCREATEPROCESSNOTIFYTYPE;

#    endif

#endif

typedef NTSTATUS NTAPI FUNC_SET_CREATE_PROCESS_NOTIFY_ROUTINE_EX2(
        PSCREATEPROCESSNOTIFYTYPE notifyType, PVOID notifyInformation, BOOLEAN remove);
typedef FUNC_SET_CREATE_PROCESS_NOTIFY_ROUTINE_EX2 *PFUNC_SET_CREATE_PROCESS_NOTIFY_ROUTINE_EX2;

#define FORT_COMMAND_LINE_LEN  512
#define FORT_COMMAND_LINE_SIZE (FORT_COMMAND_LINE_LEN * sizeof(WCHAR))

typedef struct fort_psinfo_hash
{
    BOOL log_start; /* log the process's PROC_START */

    tommy_key_t pid_hash;
    DWORD processId;
    DWORD parentProcessId;

    INT64 createTime;

    PFILE_OBJECT fileObject;

    PCFORT_APP_PATH path;
    PFORT_PSNAME_NODE image_name;
    PCUNICODE_STRING commandLine;
    PCUNICODE_STRING serviceName;

    FORT_PSFILE file;
} FORT_PSINFO_HASH, *PFORT_PSINFO_HASH;

typedef const FORT_PSINFO_HASH *PCFORT_PSINFO_HASH;

typedef struct fort_pstree_notify_arg
{
    PEPROCESS process;
    HANDLE processId;
    PPS_CREATE_NOTIFY_INFO createInfo;
} FORT_PSTREE_NOTIFY_ARG, *PFORT_PSTREE_NOTIFY_ARG;

typedef const FORT_PSTREE_NOTIFY_ARG *PCFORT_PSTREE_NOTIFY_ARG;

#define fort_pstree_proc_hash(process_id) tommy_inthash_u32((UINT32) (process_id))

#define fort_pstree_get_proc(ps_tree, index)                                                       \
    ((PFORT_PSNODE) tommy_arrayof_ref(&(ps_tree)->procs, (index)))

inline static BOOL fort_is_system_process(DWORD processId, DWORD parentProcessId)
{
    /* System (sub)processes */
    return (processId == 0 || processId == FORT_SYSTEM_PROCESS_ID
            || parentProcessId == FORT_SYSTEM_PROCESS_ID);
}

static NTSTATUS GetFileDosDeviceName(PFILE_OBJECT fileObject, PFORT_PATH_BUFFER pb)
{
    POBJECT_NAME_INFORMATION nameInfo;
    NTSTATUS status = IoQueryFileDosDeviceName(fileObject, &nameInfo);

    if (!NT_SUCCESS(status))
        return status;

    PUNICODE_STRING name = &nameInfo->Name;

    const UINT16 name_size = name->Length;

    fort_path_buffer_free(pb);

    /* Copy the name to the driver's non-paged buffer, it's used under spin locks */
    if (fort_path_buffer_alloc(pb, name_size + sizeof(WCHAR))) {
        const PWCHAR name_buf = pb->buffer;

        UNICODE_STRING nameString = {
            .Length = name_size,
            .MaximumLength = name_size,
            .Buffer = name_buf,
        };

        RtlDowncaseUnicodeString(&nameString, name, FALSE);
        name_buf[0] = RtlUpcaseUnicodeChar(name_buf[0]);
        name_buf[name_size / sizeof(WCHAR)] = L'\0';

        pb->path.len = name_size;
        pb->path.buffer = name_buf;
    } else {
        status = STATUS_INSUFFICIENT_RESOURCES;
    }

    fort_mem_free_notag(nameInfo);

    return status;
}

static NTSTATUS GetImageNameFileObject(PCFORT_APP_PATH path, PFILE_OBJECT *fileObj)
{
    NTSTATUS status;

    /* Open the file */
    HANDLE fileHandle;
    {
        UNICODE_STRING volume = {
            .Length = path->len,
            .MaximumLength = path->len,
            .Buffer = (PWCHAR) path->buffer,
        };

        status = fort_file_open(&volume, &fileHandle);
        if (!NT_SUCCESS(status))
            return status;
    }

    /* Get the file object */
    status =
            ObReferenceObjectByHandle(fileHandle, FILE_ALL_ACCESS, NULL, KernelMode, fileObj, NULL);

    ZwClose(fileHandle);

    return status;
}

inline static NTSTATUS GetProcessImageNameBuffer(
        HANDLE processHandle, PFORT_PATH_BUFFER pb, DWORD bufferSize, NTSTATUS status)
{
    if (bufferSize == 0)
        return status;

    if (!fort_path_buffer_alloc(pb, bufferSize + sizeof(WCHAR)))
        return STATUS_INSUFFICIENT_RESOURCES;

    ULONG outLength;
    status = ZwQueryInformationProcess(
            processHandle, ProcessImageFileName, pb->buffer, bufferSize, &outLength);

    return status;
}

static NTSTATUS GetProcessImageName(HANDLE processHandle, PFORT_PATH_BUFFER pb)
{
    NTSTATUS status;

    const DWORD bufSize = FORT_PATH_BUFFER_DATA_MIN_SIZE - sizeof(WCHAR);

    ULONG outLength = 0;
    status = ZwQueryInformationProcess(
            processHandle, ProcessImageFileName, &pb->data, bufSize, &outLength);

    if (!NT_SUCCESS(status)) {
        status = GetProcessImageNameBuffer(processHandle, pb, outLength, status);

        if (!NT_SUCCESS(status))
            return status;
    }

    PUNICODE_STRING path_str = pb->buffer ? pb->buffer : pb->data;

    const UINT16 path_size = path_str->Length;
    if (path_size == 0)
        return STATUS_OBJECT_NAME_NOT_FOUND;

    pb->path.len = path_size;
    pb->path.buffer = path_str->Buffer;

    return STATUS_SUCCESS;
}

/* The UNC path of the image's NT path; its buffer has a place for the terminating zero */
static BOOL GetImagePathNetworkName(PFORT_PATH_BUFFER pb)
{
    PFORT_APP_PATH path = &pb->path;

    const PWCHAR name_buf = (PWCHAR) path->buffer;

    UNICODE_STRING nameString = {
        .Length = path->len,
        .MaximumLength = path->len,
        .Buffer = name_buf,
    };

    RtlDowncaseUnicodeString(&nameString, &nameString, FALSE);
    name_buf[path->len / sizeof(WCHAR)] = L'\0';

    return fort_path_mup_adjust(path);
}

/* The DOS path of the image's NT path, which GetProcessImageName() returned with imageStatus */
static NTSTATUS GetImagePathDosDeviceName(PFORT_PATH_BUFFER pb, NTSTATUS imageStatus)
{
    NTSTATUS status;

    if (!NT_SUCCESS(imageStatus))
        return imageStatus;

    PFILE_OBJECT fileObject = NULL;
    status = GetImageNameFileObject(&pb->path, &fileObject);
    if (!NT_SUCCESS(status)) {
        /* The user's file on a network share can't be opened by the driver */
        return GetImagePathNetworkName(pb) ? STATUS_SUCCESS : status;
    }

    status = GetFileDosDeviceName(fileObject, pb);

    ObDereferenceObject(fileObject);

    return status;
}

static INT64 GetProcessCreateTime(HANDLE processHandle)
{
    KERNEL_USER_TIMES times = { 0 };

    const NTSTATUS status =
            ZwQueryInformationProcess(processHandle, ProcessTimes, &times, sizeof(times), NULL);

    return NT_SUCCESS(status) ? times.CreateTime.QuadPart : 0;
}

static HANDLE OpenProcessById(DWORD processId)
{
    NTSTATUS status;

    PEPROCESS peProcess;
    status = PsLookupProcessByProcessId((HANDLE) (ptrdiff_t) processId, &peProcess);
    if (!NT_SUCCESS(status)) {
        LOG("PsTree: Lookup Process Error: pid=%d %x\n", processId, status);
        return NULL;
    }

    HANDLE processHandle;
    status = ObOpenObjectByPointer(
            peProcess, OBJ_KERNEL_HANDLE, NULL, 0, 0, KernelMode, &processHandle);

    ObDereferenceObject(peProcess);

    if (!NT_SUCCESS(status)) {
        LOG("PsTree: Open Process Object Error: pid=%d %x\n", processId, status);
        return NULL;
    }

    return processHandle;
}

UCHAR fort_pstree_flags_set(PFORT_PSTREE ps_tree, UCHAR flags, BOOL on)
{
    return on ? InterlockedOr8(&ps_tree->flags, flags) : InterlockedAnd8(&ps_tree->flags, ~flags);
}

UCHAR fort_pstree_flags(PFORT_PSTREE ps_tree)
{
    return fort_pstree_flags_set(ps_tree, 0, TRUE);
}

static BOOL fort_pstree_svchost_name_check(
        PCUNICODE_STRING commandLine, PUNICODE_STRING serviceName)
{
    if (commandLine == NULL)
        return FALSE;

    UNICODE_STRING argName;
    RtlInitUnicodeString(&argName, L"-s ");

    if (!fort_command_line_arg(commandLine, &argName, serviceName))
        return FALSE;

    return (serviceName->Length < FORT_PSTREE_NAME_LEN_MAX_SIZE);
}

static PFORT_PSNAME_NODE fort_pstree_create_service_name(
        PFORT_PSTREE ps_tree, PCUNICODE_STRING serviceName)
{
    const USHORT nameLen = serviceName->Length;
    if (nameLen >= FORT_PSTREE_NAME_LEN_MAX_SIZE)
        return NULL;

    WCHAR data[(FORT_SVCHOST_PREFIX_SIZE + FORT_PSTREE_NAME_LEN_MAX_SIZE) / sizeof(WCHAR)];
    RtlCopyMemory(data, FORT_SVCHOST_PREFIX, FORT_SVCHOST_PREFIX_SIZE);

    UNICODE_STRING nameString;
    nameString.Length = nameLen;
    nameString.MaximumLength = nameLen;
    nameString.Buffer = (PWSTR) ((PCHAR) data + FORT_SVCHOST_PREFIX_SIZE);

    /* RtlDowncaseUnicodeString() must be called in <DISPATCH level only! */
    fort_ascii_downcase(&nameString, serviceName);

    const FORT_APP_PATH path = {
        .len = FORT_SVCHOST_PREFIX_SIZE + nameLen,
        .buffer = data,
    };

    return fort_psname_get(ps_tree->ps_names, &path);
}

static void fort_pstree_proc_set_service_name(PFORT_PSNODE proc, PFORT_PSNAME_NODE ps_name)
{
    assert(proc->ps_name == NULL);

    proc->ps_name = ps_name;

    if (ps_name != NULL) {
        /* Service can't inherit parent's name */
        proc->ps_opt.flags |= FORT_PSNODE_NAME_CUSTOM;
    }
}

static void fort_pstree_proc_check_svchost(
        PFORT_PSTREE ps_tree, PCFORT_PSINFO_HASH psi, PFORT_PSNODE proc)
{
    if (!fort_svchost_path_check(psi->path))
        return;

    proc->ps_opt.flags |= FORT_PSNODE_IS_SVCHOST;

    if (psi->serviceName == NULL)
        return;

    PFORT_PSNAME_NODE ps_name = fort_pstree_create_service_name(ps_tree, psi->serviceName);

    fort_pstree_proc_set_service_name(proc, ps_name);
}

static PFORT_PSNODE fort_pstree_proc_new(PFORT_PSTREE ps_tree, tommy_key_t pid_hash)
{
    tommy_hashdyn_node *proc_node = tommy_list_tail(&ps_tree->free_procs);

    if (proc_node != NULL) {
        tommy_list_remove_existing(&ps_tree->free_procs, proc_node);
    } else {
        proc_node = tommy_arrayof_insert_tail(&ps_tree->procs);
    }

    tommy_hashdyn_insert(&ps_tree->procs_map, proc_node, /*ps_name=*/NULL, pid_hash);

    ++ps_tree->procs_n;

    return (PFORT_PSNODE) proc_node;
}

static void fort_pstree_proc_del(PFORT_PSTREE ps_tree, PFORT_PSNODE proc)
{
    --ps_tree->procs_n;

    /* Release the name */
    fort_psname_put(ps_tree->ps_names, proc->ps_name);
    fort_psname_put(ps_tree->ps_names, proc->image_name);

    proc->ps_name = NULL;
    proc->image_name = NULL;
    proc->allowed_time = 0;
    proc->process_id = 0;

    RtlZeroMemory(&proc->file, sizeof(FORT_PSFILE));

    proc->file_state = FORT_PSNODE_FILE_UNCHECKED;
    RtlZeroMemory(&proc->app_file, sizeof(FORT_APP_FILE));
    proc->file_app_id = 0;

    /* Delete from procs map */
    tommy_hashdyn_remove_existing(&ps_tree->procs_map, (tommy_hashdyn_node *) proc);

    fort_tommy_list_insert_tail(&ps_tree->free_procs, (tommy_node *) proc);
}

static int fort_pstree_proc_cmp(const void *arg, const void *obj)
{
    const DWORD *processId = arg;
    const FORT_PSNODE *proc = obj;

    return proc->process_id != *processId;
}

static PFORT_PSNODE fort_pstree_find_proc_hash(
        PFORT_PSTREE ps_tree, DWORD processId, tommy_key_t pid_hash)
{
    return (PFORT_PSNODE) fort_tommy_hashdyn_find_node(
            &ps_tree->procs_map, &fort_pstree_proc_cmp, &processId, pid_hash);
}

FORT_API PFORT_PSNODE fort_pstree_find_proc(PFORT_PSTREE ps_tree, DWORD processId)
{
    if (processId == 0)
        return NULL;

    const tommy_key_t pid_hash = fort_pstree_proc_hash(processId);

    return fort_pstree_find_proc_hash(ps_tree, processId, pid_hash);
}

inline static BOOL fort_pstree_proc_set_name(
        PFORT_PSTREE ps_tree, PFORT_PSNODE proc, PCFORT_APP_PATH path)
{
    proc->ps_name = fort_psname_get(ps_tree->ps_names, path);

    return proc->ps_name != NULL;
}

inline static void fort_pstree_check_proc_name(PFORT_PSTREE ps_tree, PFORT_PSNODE proc,
        PCFORT_APP_PATH path, const FORT_APP_FLAGS app_flags)
{
    if (proc->ps_name == NULL) {
        if (!fort_pstree_proc_set_name(ps_tree, proc, path))
            return;

        /* The children inherit the allocated name only */
    }

    proc->ps_opt.flags |= FORT_PSNODE_NAME_INHERIT
            | (app_flags.apply_spec_child ? FORT_PSNODE_NAME_INHERIT_SPEC : 0);
}

inline static UINT16 fort_pstree_check_proc_kill(PFORT_PSNODE proc, const FORT_APP_FLAGS app_flags)
{
    const UINT16 kill_flags = (app_flags.kill_process ? FORT_PSNODE_KILL_PROCESS : 0)
            | (app_flags.kill_child ? FORT_PSNODE_KILL_CHILD : 0);

    proc->ps_opt.flags |= kill_flags;

    return kill_flags;
}

inline static void fort_pstree_check_proc_conf(PFORT_PSTREE ps_tree, PFORT_PSNODE proc,
        PCFORT_APP_PATH path, const FORT_APP_FLAGS app_flags)
{
    if (app_flags.found == 0)
        return;

    const UINT16 kill_flags = fort_pstree_check_proc_kill(proc, app_flags);

    if (kill_flags == 0 && app_flags.apply_child) {
        fort_pstree_check_proc_name(ps_tree, proc, path, app_flags);
    }
}

inline static BOOL fort_pstree_check_proc_inherited(PFORT_PSTREE ps_tree, PFORT_PSNODE proc,
        const DWORD parentProcessId, const FORT_APP_FLAGS app_flags)
{
    if (proc->ps_name != NULL)
        return FALSE;

    PFORT_PSNODE parent = fort_pstree_find_proc(ps_tree, parentProcessId);
    if (parent == NULL)
        return FALSE;

    /* The exited parent's ID is reused by a newer process */
    if (proc->create_time != 0 && parent->create_time > proc->create_time)
        return FALSE;

    const FORT_PS_FLAGS parent_flags = parent->ps_opt.flags;

    if ((parent_flags & (FORT_PSNODE_NAME_INHERIT | FORT_PSNODE_NAME_INHERITED)) == 0)
        return FALSE;

    const FORT_PS_FLAGS inherit_spec_flag = (parent_flags & FORT_PSNODE_NAME_INHERIT_SPEC);

    if (inherit_spec_flag != 0 && app_flags.apply_parent == 0)
        return FALSE;

    PFORT_PSNAME_NODE ps_name = parent->ps_name;
    assert(ps_name != NULL);

    fort_psname_ref(ps_name);
    proc->ps_name = ps_name;

    proc->ps_opt.flags |= inherit_spec_flag | FORT_PSNODE_NAME_INHERITED;

    return TRUE;
}

inline static FORT_APP_DATA fort_pstree_find_app_data(PFORT_CONF_REF conf_ref, PCFORT_APP_PATH path)
{
    PCFORT_CONF conf = &conf_ref->conf;

    const FORT_CONF_APP_FIND_RESULT app = conf->proc_wild
            ? fort_conf_app_find(conf, path, fort_conf_exe_find, conf_ref)
            : fort_conf_exe_find(conf, conf_ref, path);

    return app.data;
}

static void fort_pstree_check_proc_inheritance(
        PFORT_PSTREE ps_tree, PCFORT_PSINFO_HASH psi, PFORT_PSNODE proc)
{
    if (psi->path == NULL)
        return;

    /* The inherited name is checked on the process's creation only */
    if ((proc->ps_opt.flags & FORT_PSNODE_NAME_INHERITED) != 0)
        return;

    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return;

    const FORT_APP_PATH path =
            (proc->ps_name != NULL) ? fort_psname_path(proc->ps_name) : *psi->path;

    const FORT_APP_DATA app_data = fort_pstree_find_app_data(conf_ref, &path);

    const FORT_APP_FLAGS app_flags = app_data.flags;

    if (!fort_pstree_check_proc_inherited(ps_tree, proc, psi->parentProcessId, app_flags)) {
        fort_pstree_check_proc_conf(ps_tree, proc, &path, app_flags);
    } else if (app_flags.found != 0) {
        /* The inherited name doesn't cancel the process's own kill flags */
        fort_pstree_check_proc_kill(proc, app_flags);
    }

    fort_conf_ref_put(device_conf, conf_ref);
}

static PFORT_PSNODE fort_pstree_handle_new_proc(PFORT_PSTREE ps_tree, PCFORT_PSINFO_HASH psi)
{
    PFORT_PSNODE proc = fort_pstree_proc_new(ps_tree, psi->pid_hash);
    if (proc == NULL)
        return NULL;

    proc->create_time = psi->createTime;
    proc->process_id = psi->processId;
    proc->ps_opt.flags = FORT_PSNODE_FOUND;
    proc->ps_opt.path_drive = fort_path_drive_get(psi->path);

    fort_pstree_proc_check_svchost(ps_tree, psi, proc);

    return proc;
}

inline static BOOL fort_pstree_check_kill_proc(
        PPS_CREATE_NOTIFY_INFO createInfo, const FORT_PS_FLAGS ps_flags, const UINT16 killFlag)
{
    if ((ps_flags & killFlag) != 0) {
        createInfo->CreationStatus = STATUS_ACCESS_DENIED;
        /* later arrives notification about the process's close event */
        return TRUE;
    }
    return FALSE;
}

inline static void fort_pstree_handle_existing_proc(
        PFORT_PSTREE ps_tree, PCFORT_PSINFO_HASH psi, PFORT_PSNODE proc)
{
    /* The existing process may be added without the time, e.g. by the services' update */
    if (psi->createTime != 0) {
        proc->create_time = psi->createTime;
    }

    /* The existing process may be added without the service name, e.g. by the enumeration */
    if (proc->ps_name == NULL) {
        fort_pstree_proc_check_svchost(ps_tree, psi, proc);
    }
}

inline static void fort_pstree_proc_set_image_name(PFORT_PSNODE proc, PFORT_PSNAME_NODE image_name)
{
    if (image_name == NULL || proc->image_name != NULL)
        return;

    fort_psname_ref(image_name);
    proc->image_name = image_name;
}

inline static void fort_pstree_proc_set_file(PFORT_PSNODE proc, PCFORT_PSFILE file)
{
    /* Without the ID the path's current file is checked, unless the image is open for writing */
    if (file->file_id == 0 && !file->writable)
        return;

    proc->file = *file;
}

inline static FORT_PS_FLAGS fort_pstree_handle_opened_proc_locked(
        PFORT_PSTREE ps_tree, PFORT_PSINFO_HASH psi)
{
    PFORT_PSNODE proc = fort_pstree_find_proc_hash(ps_tree, psi->processId, psi->pid_hash);

    if (proc == NULL) {
        proc = fort_pstree_handle_new_proc(ps_tree, psi);
        if (proc == NULL)
            return 0;
    } else {
        fort_pstree_handle_existing_proc(ps_tree, psi, proc);
    }

    fort_pstree_proc_set_image_name(proc, psi->image_name);
    fort_pstree_proc_set_file(proc, &psi->file);

    fort_pstree_check_proc_inheritance(ps_tree, psi, proc);

    return proc->ps_opt.flags;
}

inline static void fort_pstree_svchost_name_copy(
        PFORT_PSINFO_HASH psi, PUNICODE_STRING serviceName, PWCHAR buffer)
{
    if (!fort_svchost_path_check(psi->path))
        return;

    UNICODE_STRING name;
    if (!fort_pstree_svchost_name_check(psi->commandLine, &name))
        return;

    RtlCopyMemory(buffer, name.Buffer, name.Length);

    serviceName->Length = name.Length;
    serviceName->MaximumLength = name.Length;
    serviceName->Buffer = buffer;

    psi->serviceName = serviceName;
}

inline static FORT_PS_FLAGS fort_pstree_handle_opened_proc(
        PFORT_PSTREE ps_tree, PFORT_PSINFO_HASH psi, PFORT_PATH_BUFFER pb, NTSTATUS imageStatus)
{
    const BOOL hasFileObject = (psi->fileObject != NULL);
    const NTSTATUS status = hasFileObject ? GetFileDosDeviceName(psi->fileObject, pb)
                                          : GetImagePathDosDeviceName(pb, imageStatus);

    if (NT_SUCCESS(status)) {
        psi->path = &pb->path;
    } else {
        if (status != STATUS_OBJECT_PATH_SYNTAX_BAD) {
            LOG("PsTree: DOS Device Name Error: %x pid=%d fo=%d\n", status, psi->processId,
                    hasFileObject);
            TRACE(FORT_PSTREE_PROCESS_PATH_ERROR, status, psi->processId, hasFileObject);
        }
    }

    /* The command line may be in paged memory, so copy the service name before the lock */
    WCHAR serviceNameBuffer[FORT_PSTREE_NAME_LEN_MAX];
    UNICODE_STRING serviceName;
    fort_pstree_svchost_name_copy(psi, &serviceName, serviceNameBuffer);

    FORT_PS_FLAGS ps_flags;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        ps_flags = fort_pstree_handle_opened_proc_locked(ps_tree, psi);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return ps_flags;
}

static BOOL fort_pstree_proc_logging(void)
{
    return fort_device_opened();
}

inline static BOOL fort_pstree_proc_start_loggable(
        PCFORT_PSINFO_HASH psi, const FORT_PS_FLAGS ps_flags)
{
    if (!psi->log_start || psi->path == NULL)
        return FALSE;

    /* The process to be killed isn't logged */
    return (ps_flags & FORT_PSNODE_KILL_PROCESS) == 0;
}

static void fort_pstree_log_proc_start(PCFORT_PSINFO_HASH psi, const FORT_PS_FLAGS ps_flags)
{
    if (!fort_pstree_proc_start_loggable(psi, ps_flags))
        return;

    const FORT_LOG_PROC_START_HEADER header = {
        .parent_process_id = psi->parentProcessId,
        .create_time = psi->createTime,
        .proc = {
            .path_len = psi->path->len,
            .process_id = psi->processId,
        },
    };

    fort_buffer_proc_start_write(&fort_device()->buffer, /*irp_info=*/NULL, &header, psi->path);
}

static void fort_pstree_log_proc_exit(DWORD processId)
{
    if (!fort_pstree_proc_logging())
        return;

    fort_buffer_proc_pid_write(
            &fort_device()->buffer, /*irp_info=*/NULL, FORT_LOG_TYPE_PROC_EXIT, processId);
}

/* The enumerated process's ID may be reused by a newer process */
inline static BOOL fort_pstree_create_time_changed(INT64 oldTime, INT64 newTime)
{
    if (oldTime == 0 || newTime == 0)
        return FALSE; /* unknown */

    return oldTime != newTime;
}

/* The image's NT path is kept as is for the DOS path, so its copy is lowered */
static PFORT_PSNAME_NODE fort_pstree_image_name_get(PFORT_PSTREE ps_tree, PCFORT_APP_PATH path)
{
    const UINT16 path_len = path->len;

    FORT_PATH_BUFFER lb;
    fort_path_buffer_init(&lb);

    PWSTR buffer = lb.data;
    if (path_len > FORT_PATH_BUFFER_DATA_MIN_SIZE) {
        if (!fort_path_buffer_alloc(&lb, path_len))
            return NULL;

        buffer = lb.buffer;
    }

    RtlCopyMemory(buffer, path->buffer, path_len);

    UNICODE_STRING pathString = {
        .Length = path_len,
        .MaximumLength = path_len,
        .Buffer = buffer,
    };

    /* As the WFP's process paths */
    RtlDowncaseUnicodeString(&pathString, &pathString, FALSE);

    const FORT_APP_PATH lowerPath = { .len = path_len, .buffer = buffer };

    PFORT_PSNAME_NODE image_name = fort_psname_get(ps_tree->ps_names, &lowerPath);

    fort_path_buffer_free(&lb);

    return image_name;
}

static BOOL fort_pstree_file_checks(void)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(device_conf);
    if (conf_ref == NULL)
        return FALSE;

    const BOOL file_checks = conf_ref->conf.file_checks;

    fort_conf_ref_put(device_conf, conf_ref);

    return file_checks;
}

static void fort_pstree_psi_get_file(PFORT_PSINFO_HASH psi)
{
    if (psi->fileObject == NULL || !fort_pstree_file_checks())
        return;

    fort_psfile_get(psi->fileObject, &psi->file);
}

static FORT_PS_FLAGS fort_pstree_handle_created_proc(PFORT_PSTREE ps_tree, PFORT_PSINFO_HASH psi)
{
    const HANDLE processHandle = OpenProcessById(psi->processId);
    if (processHandle == NULL)
        return 0;

    const INT64 createTime = GetProcessCreateTime(processHandle);

    if (fort_pstree_create_time_changed(psi->createTime, createTime)) {
        ZwClose(processHandle);
        return 0;
    }

    psi->createTime = createTime;

    FORT_PATH_BUFFER pb;
    fort_path_buffer_init(&pb);

    const NTSTATUS imageStatus = GetProcessImageName(processHandle, &pb);

    psi->image_name =
            NT_SUCCESS(imageStatus) ? fort_pstree_image_name_get(ps_tree, &pb.path) : NULL;

    fort_pstree_psi_get_file(psi);

    /* Must be called in PASSIVE level only! */
    const FORT_PS_FLAGS ps_flags = fort_pstree_handle_opened_proc(ps_tree, psi, &pb, imageStatus);

    fort_pstree_log_proc_start(psi, ps_flags);

    fort_path_buffer_free(&pb);

    fort_psname_put(ps_tree->ps_names, psi->image_name);

    ZwClose(processHandle);

    return ps_flags;
}

inline static void fort_pstree_notify_process_created(
        PFORT_PSTREE ps_tree, PPS_CREATE_NOTIFY_INFO createInfo, PFORT_PSINFO_HASH psi)
{
    if (createInfo->ImageFileName == NULL || createInfo->CommandLine == NULL)
        return;

    if (fort_is_system_process(psi->processId, psi->parentProcessId))
        return; /* skip System (sub)processes */

    psi->log_start = fort_pstree_proc_logging();
    psi->fileObject = createInfo->FileObject;
    psi->commandLine = createInfo->CommandLine;

    const FORT_PS_FLAGS ps_flags = fort_pstree_handle_created_proc(ps_tree, psi);

    if (fort_pstree_check_kill_proc(createInfo, ps_flags, FORT_PSNODE_KILL_PROCESS))
        return;

#if !defined(FORT_WIN7_COMPAT)
    /* After the PROC_START */
    fort_callout_redir_proc_file_request(psi->processId);
#endif
}

inline static void fort_pstree_notify_process_closed(
        PFORT_PSTREE ps_tree, PPS_CREATE_NOTIFY_INFO createInfo, PFORT_PSNODE proc)
{
    if (createInfo == NULL) {
        proc->ps_opt.flags |= FORT_PSNODE_CLOSED;
    } else {
        fort_pstree_proc_del(ps_tree, proc);
    }
}

inline static BOOL fort_pstree_notify_process_prepare(
        PFORT_PSTREE ps_tree, PPS_CREATE_NOTIFY_INFO createInfo, PFORT_PSINFO_HASH psi)
{
    BOOL res = TRUE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);

    PFORT_PSNODE proc = fort_pstree_find_proc_hash(ps_tree, psi->processId, psi->pid_hash);
    if (proc != NULL) {
        fort_pstree_notify_process_closed(ps_tree, createInfo, proc);
    } else if (createInfo == NULL) {
        res = FALSE; /* the unknown process's exit isn't logged */
    }

    /* Check parent process */
    if (createInfo != NULL && !fort_is_system_process(psi->parentProcessId, -1)) {
        const tommy_key_t ppid_hash = fort_pstree_proc_hash(psi->parentProcessId);
        PFORT_PSNODE parentProc =
                fort_pstree_find_proc_hash(ps_tree, psi->parentProcessId, ppid_hash);

        if (parentProc != NULL) {
            res = !fort_pstree_check_kill_proc(
                    createInfo, parentProc->ps_opt.flags, FORT_PSNODE_KILL_CHILD);
        }
    }

    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return res;
}

inline static void fort_pstree_notify_process(PFORT_PSTREE ps_tree, PCFORT_PSTREE_NOTIFY_ARG pna)
{
    PPS_CREATE_NOTIFY_INFO createInfo = pna->createInfo;
    const DWORD parentProcessId =
            (DWORD) (ptrdiff_t) (createInfo != NULL ? createInfo->ParentProcessId : 0);
    const DWORD processId = (DWORD) (ptrdiff_t) pna->processId;

    FORT_PSINFO_HASH psi = {
        .pid_hash = fort_pstree_proc_hash(processId),
        .processId = processId,
        .parentProcessId = parentProcessId,
    };

#ifdef FORT_DEBUG
    if (createInfo == NULL) {
        LOG("PsTree: CLOSED pid=%d\n", processId);
    } else {
        LOG("PsTree: NEW pid=%d ppid=%d IMG=[%wZ] CMD=[%wZ]\n", processId, parentProcessId,
                createInfo->ImageFileName, createInfo->CommandLine);
    }
#endif

    if (!fort_pstree_notify_process_prepare(ps_tree, createInfo, &psi))
        return;

    if (createInfo == NULL) {
        fort_pstree_log_proc_exit(processId);

        fort_pending_block_proc_file(&fort_device()->pending, processId);
    } else {
        /* The exited process's ID may be reused, so the new process's flows will log it again */
        fort_flow_proc_unlog(&fort_device()->stat, processId);

        fort_pstree_notify_process_created(ps_tree, createInfo, &psi);
    }
}

static NTSTATUS fort_pstree_notify_expand(PVOID param)
{
    PCFORT_PSTREE_NOTIFY_ARG pna = param;

    PFORT_PSTREE ps_tree = &fort_device()->ps_tree;

    fort_pstree_notify_process(ps_tree, pna);

    return STATUS_SUCCESS;
}

static void NTAPI fort_pstree_notify(
        PEPROCESS process, HANDLE processId, PPS_CREATE_NOTIFY_INFO createInfo)
{
    FORT_PSTREE_NOTIFY_ARG pna = {
        .process = process,
        .processId = processId,
        .createInfo = createInfo,
    };

    fort_expand_stack(&fort_pstree_notify_expand, &pna);
}

static void fort_pstree_update(PFORT_PSTREE ps_tree, BOOL active)
{
    const UCHAR flags = fort_pstree_flags_set(ps_tree, FORT_PSTREE_ACTIVE, active);
    const BOOL was_active = (flags & FORT_PSTREE_ACTIVE) != 0;

    if (was_active == active)
        return;

    PCREATE_PROCESS_NOTIFY_ROUTINE_EX notifyRoutine = FORT_CALLBACK(
            FORT_CALLBACK_PSTREE_NOTIFY, PCREATE_PROCESS_NOTIFY_ROUTINE_EX, &fort_pstree_notify);

    const NTSTATUS status =
#if defined(FORT_WIN7_COMPAT)
            PsSetCreateProcessNotifyRoutineEx(notifyRoutine, /*remove=*/!active);
#else
            PsSetCreateProcessNotifyRoutineEx2(
                    PsCreateProcessNotifySubsystems, notifyRoutine, /*remove=*/!active);
#endif

    if (!NT_SUCCESS(status)) {
        LOG("PsTree: Update Error: %x\n", status);
        TRACE(FORT_PSTREE_UPDATE_ERROR, status, 0, 0);

        /* Keep the process monitor's actual state */
        fort_pstree_flags_set(ps_tree, FORT_PSTREE_ACTIVE, was_active);
    }
}

FORT_API void fort_pstree_open(PFORT_PSTREE ps_tree, PFORT_PSNAMES ps_names)
{
    ps_tree->ps_names = ps_names;

    tommy_list_init(&ps_tree->free_procs);

    tommy_arrayof_init(&ps_tree->procs, sizeof(FORT_PSNODE));
    tommy_hashdyn_init(&ps_tree->procs_map);

    KeInitializeSpinLock(&ps_tree->lock);

    fort_pstree_update(ps_tree, /*active=*/TRUE); /* Start process monitor */
}

FORT_API BOOL fort_pstree_close(PFORT_PSTREE ps_tree)
{
    fort_pstree_update(ps_tree, /*active=*/FALSE); /* Stop process monitor */

    /* The process monitor still uses the data on its removal error */
    if ((fort_pstree_flags(ps_tree) & FORT_PSTREE_ACTIVE) != 0)
        return FALSE;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        tommy_arrayof_done(&ps_tree->procs);
        tommy_hashdyn_done(&ps_tree->procs_map);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return TRUE;
}

inline static void fort_pstree_enum_process_check_kill(
        const DWORD processId, const FORT_PS_FLAGS ps_flags)
{
    const BOOL is_kill_process = (ps_flags & FORT_PSNODE_KILL_PROCESS) != 0;

    if (is_kill_process) {
        fort_buffer_proc_pid_write(
                &fort_device()->buffer, /*irp_info=*/NULL, FORT_LOG_TYPE_PROC_KILL, processId);
    }
}

inline static void fort_pstree_enum_process(
        PFORT_PSTREE ps_tree, PSYSTEM_PROCESSES processEntry, BOOL log_start)
{
    const DWORD processId = (DWORD) processEntry->ProcessId;
    const DWORD parentProcessId = (DWORD) processEntry->ParentProcessId;

    if (fort_is_system_process(processId, parentProcessId))
        return; /* skip System (sub)processes */

    FORT_PSINFO_HASH psi = {
        .log_start = log_start,
        .pid_hash = fort_pstree_proc_hash(processId),
        .processId = processId,
        .parentProcessId = parentProcessId,
        .createTime = processEntry->CreateTime.QuadPart,
    };

    const FORT_PS_FLAGS ps_flags = fort_pstree_handle_created_proc(ps_tree, &psi);

    fort_pstree_enum_process_check_kill(processId, ps_flags);
}

inline static void fort_pstree_enum_processes_loop(
        PFORT_PSTREE ps_tree, PSYSTEM_PROCESSES processEntry, BOOL log_start)
{
    for (;;) {
        fort_pstree_enum_process(ps_tree, processEntry, log_start);

        const ULONG nextEntryOffset = processEntry->NextEntryOffset;
        if (nextEntryOffset == 0)
            break;

        processEntry = (PSYSTEM_PROCESSES) ((PUCHAR) processEntry + nextEntryOffset);
    }
}

FORT_API void fort_pstree_enum_processes(PFORT_PSTREE ps_tree, BOOL log_start)
{
    NTSTATUS status;

    ULONG bufferSize;
    status = ZwQuerySystemInformation(SystemProcessInformation, NULL, 0, &bufferSize);
    if (status != STATUS_INFO_LENGTH_MISMATCH)
        return;

    bufferSize *= 2; /* for possibly new created processes/threads */
    bufferSize = FORT_ALIGN_SIZE(bufferSize, sizeof(PVOID));

    PVOID buffer = fort_mem_alloc(bufferSize, FORT_PSTREE_POOL_TAG);
    if (buffer == NULL)
        return;

    status = ZwQuerySystemInformation(SystemProcessInformation, buffer, bufferSize, NULL);
    if (NT_SUCCESS(status)) {
        fort_pstree_enum_processes_loop(ps_tree, buffer, log_start);
    } else {
        LOG("PsTree: Enum Processes Error: %x\n", status);
        TRACE(FORT_PSTREE_ENUM_PROCESSES_ERROR, status, 0, 0);
    }

    fort_mem_free(buffer, FORT_PSTREE_POOL_TAG);
}

typedef PFORT_PSNAME_NODE fort_pstree_proc_psname_func(PFORT_PSNODE proc, PFORT_PS_OPT ps_opt);

static PFORT_PSNAME_NODE fort_pstree_proc_name(PFORT_PSNODE proc, PFORT_PS_OPT ps_opt)
{
    *ps_opt = proc->ps_opt;

    if ((ps_opt->flags & (FORT_PSNODE_NAME_INHERIT | FORT_PSNODE_NAME_CUSTOM))
            == FORT_PSNODE_NAME_INHERIT)
        return NULL;

    return proc->ps_name;
}

static PFORT_PSNAME_NODE fort_pstree_proc_image_name(PFORT_PSNODE proc, PFORT_PS_OPT ps_opt)
{
    UNUSED(ps_opt);

    return proc->image_name;
}

static PFORT_PSNAME_NODE fort_pstree_get_proc_psname_locked(PFORT_PSTREE ps_tree, DWORD processId,
        fort_pstree_proc_psname_func *psname_func, PFORT_PS_OPT ps_opt)
{
    PFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, processId);
    if (proc == NULL)
        return NULL;

    PFORT_PSNAME_NODE ps_name = psname_func(proc, ps_opt);
    if (ps_name == NULL)
        return NULL;

    /* The process may be deleted, while its name is used */
    fort_psname_ref(ps_name);

    return ps_name;
}

static PFORT_PSNAME_NODE fort_pstree_get_proc_psname(PFORT_PSTREE ps_tree, DWORD processId,
        fort_pstree_proc_psname_func *psname_func, PFORT_PS_OPT ps_opt)
{
    PFORT_PSNAME_NODE ps_name;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        ps_name = fort_pstree_get_proc_psname_locked(ps_tree, processId, psname_func, ps_opt);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return ps_name;
}

FORT_API PFORT_PSNAME_NODE fort_pstree_get_proc_name(
        PFORT_PSTREE ps_tree, DWORD processId, PFORT_APP_PATH path, PFORT_PS_OPT ps_opt)
{
    PFORT_PSNAME_NODE ps_name =
            fort_pstree_get_proc_psname(ps_tree, processId, &fort_pstree_proc_name, ps_opt);

    if (ps_name != NULL) {
        *path = fort_psname_path(ps_name);
    }

    return ps_name;
}

FORT_API PFORT_PSNAME_NODE fort_pstree_get_proc_image_name(PFORT_PSTREE ps_tree, DWORD processId)
{
    FORT_PS_OPT ps_opt;

    return fort_pstree_get_proc_psname(ps_tree, processId, &fort_pstree_proc_image_name, &ps_opt);
}

inline static INT64 fort_pstree_allowed_time(UINT32 seconds)
{
    if (seconds == 0)
        return MAXINT64; /* till the process's exit */

    return (INT64) KeQueryInterruptTime() + (INT64) seconds * 10000000;
}

static BOOL fort_pstree_proc_allow_locked(
        PFORT_PSTREE ps_tree, DWORD processId, INT64 allowed_time)
{
    PFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, processId);
    if (proc == NULL || (proc->ps_opt.flags & FORT_PSNODE_CLOSED) != 0)
        return FALSE;

    proc->allowed_time = allowed_time;

    return TRUE;
}

FORT_API BOOL fort_pstree_proc_allow(PFORT_PSTREE ps_tree, PCFORT_PROC_ALLOW proc_allow)
{
    const INT64 allowed_time = fort_pstree_allowed_time(proc_allow->seconds);

    BOOL res;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        res = fort_pstree_proc_allow_locked(ps_tree, proc_allow->process_id, allowed_time);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return res;
}

FORT_API BOOL fort_pstree_proc_allowed(PFORT_PSTREE ps_tree, DWORD processId)
{
    INT64 allowed_time = 0;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        PFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, processId);
        if (proc != NULL) {
            allowed_time = proc->allowed_time;
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return allowed_time > (INT64) KeQueryInterruptTime();
}

FORT_API BOOL fort_pstree_proc_closed(PFORT_PSTREE ps_tree, DWORD processId)
{
    BOOL closed;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        PCFORT_PSNODE proc = fort_pstree_find_proc(ps_tree, processId);

        closed = (proc != NULL && (proc->ps_opt.flags & FORT_PSNODE_CLOSED) != 0);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return closed;
}

FORT_API void fort_pstree_procs_answers_clear(PFORT_PSTREE ps_tree)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        tommy_arrayof *procs = &ps_tree->procs;
        const tommy_size_t count = tommy_arrayof_size(procs);

        for (tommy_size_t i = 0; i < count; ++i) {
            PFORT_PSNODE proc = tommy_arrayof_ref(procs, i);
            proc->allowed_time = 0;
            proc->file_state = FORT_PSNODE_FILE_UNCHECKED;
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

inline static PFORT_PSNODE fort_pstree_new_service_proc(
        PFORT_PSTREE ps_tree, tommy_key_t pid_hash, DWORD processId)
{
    PFORT_PSNODE proc = fort_pstree_proc_new(ps_tree, pid_hash);
    if (proc == NULL)
        return NULL;

    proc->create_time = 0; /* unknown */
    proc->process_id = processId;
    proc->ps_opt.flags = FORT_PSNODE_IS_SVCHOST | FORT_PSNODE_FOUND;
    proc->ps_opt.path_drive = fort_path_drive_get(NULL);

    return proc;
}

inline static void fort_pstree_update_service_proc(
        PFORT_PSTREE ps_tree, PCUNICODE_STRING serviceName, DWORD processId)
{
    const tommy_key_t pid_hash = fort_pstree_proc_hash(processId);

    PFORT_PSNODE proc = fort_pstree_find_proc_hash(ps_tree, processId, pid_hash);
    if (proc == NULL) {
        proc = fort_pstree_new_service_proc(ps_tree, pid_hash, processId);
        if (proc == NULL)
            return;
    } else if ((proc->ps_opt.flags & (FORT_PSNODE_IS_SVCHOST | FORT_PSNODE_CLOSED))
            != FORT_PSNODE_IS_SVCHOST) {

        /* The service's process ID may be reused by another process */
        return;
    }

    if (proc->ps_name == NULL) {
        PFORT_PSNAME_NODE ps_name = fort_pstree_create_service_name(ps_tree, serviceName);

        fort_pstree_proc_set_service_name(proc, ps_name);
    }
}

static int fort_pstree_update_service(
        PFORT_PSTREE ps_tree, PCFORT_SERVICE_INFO service, const PCHAR end_data)
{
    if ((PCHAR) service + FORT_SERVICE_INFO_NAME_OFF > end_data)
        return 0;

    UNICODE_STRING serviceName;
    serviceName.Length = service->name_len;
    serviceName.MaximumLength = serviceName.Length;
    serviceName.Buffer = (PWSTR) service->name;

    if ((PCHAR) service + FORT_SERVICE_INFO_NAME_OFF + serviceName.Length > end_data)
        return 0;

    fort_pstree_update_service_proc(ps_tree, &serviceName, service->process_id);

    return FORT_SERVICE_INFO_NAME_OFF + FORT_CONF_STR_DATA_SIZE(serviceName.Length);
}

FORT_API void fort_pstree_update_services(
        PFORT_PSTREE ps_tree, PCFORT_SERVICE_INFO_LIST services, ULONG data_len)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&ps_tree->lock, &lock_queue);
    {
        PCHAR data = (PCHAR) services->data;
        const PCHAR end_data = data + data_len;

        UINT16 n = services->services_n;
        while (n-- > 0) {
            const int size =
                    fort_pstree_update_service(ps_tree, (PFORT_SERVICE_INFO) data, end_data);
            if (size == 0)
                break;

            data += size;
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);
}
