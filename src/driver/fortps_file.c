/* Fort Firewall Process's Image File */

#include "fortps_file.h"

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
