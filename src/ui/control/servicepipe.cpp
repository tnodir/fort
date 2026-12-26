#include "servicepipe.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <sddl.h>

#include <util/osutil.h>

namespace {

// The system and the administrators: full access.
// Everyone: read and write, without FILE_CREATE_PIPE_INSTANCE.
inline constexpr const wchar_t *pipeSddl = L"D:(A;;FA;;;SY)(A;;FA;;;BA)(A;;0x12019b;;;WD)";

HANDLE createFirstInstance(const QString &path)
{
    SECURITY_ATTRIBUTES sa = { .nLength = sizeof(sa) };

    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                pipeSddl, SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr))
        return INVALID_HANDLE_VALUE;

    const HANDLE handle = CreateNamedPipeW(qUtf16Printable(path),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            PIPE_UNLIMITED_INSTANCES, /*nOutBufferSize=*/0, /*nInBufferSize=*/0,
            /*nDefaultTimeOut=*/3000, &sa);

    const DWORD error = GetLastError();
    LocalFree(sa.lpSecurityDescriptor);
    SetLastError(error);

    return handle;
}

}

ServicePipe::~ServicePipe()
{
    if (m_handle) {
        CloseHandle(m_handle);
    }
}

bool ServicePipe::create(const QString &name)
{
    const HANDLE handle = createFirstInstance(R"(\\.\pipe\)" + name);
    if (handle == INVALID_HANDLE_VALUE) {
        m_errorString = OsUtil::errorMessage();
        return false;
    }

    m_handle = handle;

    // The clients have to connect to the server's instances only
    DisconnectNamedPipe(m_handle);

    return true;
}
