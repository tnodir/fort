#include "um_ntifs.h"

WCHAR RtlUpcaseUnicodeChar(WCHAR sourceCharacter)
{
    return sourceCharacter;
}

NTSTATUS RtlDowncaseUnicodeString(PUNICODE_STRING destinationString, PCUNICODE_STRING sourceString,
        BOOLEAN allocateDestinationString)
{
    UNUSED(destinationString);
    UNUSED(sourceString);
    UNUSED(allocateDestinationString);
    return STATUS_SUCCESS;
}

NTSTATUS PsLookupProcessByProcessId(HANDLE processId, PEPROCESS *process)
{
    UNUSED(processId);
    UNUSED(process);
    return STATUS_SUCCESS;
}

NTSTATUS ObOpenObjectByPointer(PVOID object, ULONG handleAttributes,
        PACCESS_STATE passedAccessState, ACCESS_MASK desiredAccess, POBJECT_TYPE objectType,
        KPROCESSOR_MODE accessMode, PHANDLE handle)
{
    UNUSED(object);
    UNUSED(handleAttributes);
    UNUSED(passedAccessState);
    UNUSED(desiredAccess);
    UNUSED(objectType);
    UNUSED(accessMode);
    UNUSED(handle);
    return STATUS_SUCCESS;
}

NTSTATUS IoQueryFileDosDeviceName(
        PFILE_OBJECT fileObject, POBJECT_NAME_INFORMATION *objectNameInformation)
{
    UNUSED(fileObject);
    UNUSED(objectNameInformation);
    return STATUS_SUCCESS;
}

NTSTATUS IoQueryFileInformation(PFILE_OBJECT fileObject,
        FILE_INFORMATION_CLASS fileInformationClass, ULONG length, PVOID fileInformation,
        PULONG returnedLength)
{
    UNUSED(fileObject);
    UNUSED(fileInformationClass);
    UNUSED(length);
    UNUSED(fileInformation);
    UNUSED(returnedLength);
    return STATUS_SUCCESS;
}

NTSTATUS IoQueryVolumeInformation(PFILE_OBJECT fileObject, FS_INFORMATION_CLASS fsInformationClass,
        ULONG length, PVOID fsInformation, PULONG returnedLength)
{
    UNUSED(fileObject);
    UNUSED(fsInformationClass);
    UNUSED(length);
    UNUSED(fsInformation);
    UNUSED(returnedLength);
    return STATUS_SUCCESS;
}

ULONG MmDoesFileHaveUserWritableReferences(PSECTION_OBJECT_POINTERS sectionPointer)
{
    UNUSED(sectionPointer);
    return 0;
}

ULONG IoGetRequestorProcessId(PIRP irp)
{
    UNUSED(irp);
    return GetCurrentProcessId();
}

void KeStackAttachProcess(PRKPROCESS process, PRKAPC_STATE apcState)
{
    UNUSED(process);
    UNUSED(apcState);
}

void KeUnstackDetachProcess(PRKAPC_STATE apcState)
{
    UNUSED(apcState);
}

ULONG RtlRandomEx(PULONG seed)
{
    UNUSED(seed);
    return 0;
}
