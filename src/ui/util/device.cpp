#include "device.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>
#include <winioctl.h>

Device::IoOverlapped::IoOverlapped()
{
    static_assert(sizeof(OVERLAPPED) <= sizeof(m_data));

    // Own event: the handle itself is signaled by any completed I/O on it
    overlapped()->hEvent = CreateEventW(nullptr, /*bManualReset=*/TRUE, /*bInitialState=*/FALSE,
            /*lpName=*/nullptr);
}

Device::IoOverlapped::~IoOverlapped()
{
    const HANDLE eventHandle = overlapped()->hEvent;

    if (eventHandle) {
        CloseHandle(eventHandle);
    }
}

LPOVERLAPPED Device::IoOverlapped::overlapped()
{
    return (LPOVERLAPPED) m_data;
}

void Device::IoOverlapped::reset()
{
    LPOVERLAPPED ov = overlapped();

    const HANDLE eventHandle = ov->hEvent;
    ZeroMemory(ov, sizeof(OVERLAPPED));
    ov->hEvent = eventHandle;
}

Device::Device() : m_handle(INVALID_HANDLE_VALUE) { }

Device::~Device()
{
    close();
}

bool Device::isOpened() const
{
    return (m_handle != INVALID_HANDLE_VALUE);
}

bool Device::open(const QString &filePath, quint32 flags)
{
    const DWORD access = GENERIC_READ | ((flags & ReadWrite) != 0 ? GENERIC_WRITE : 0);
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const DWORD creation = OPEN_EXISTING;
    const DWORD attr = FILE_ATTRIBUTE_NORMAL | (SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION)
            | ((flags & Overlapped) != 0 ? FILE_FLAG_OVERLAPPED : 0);

    m_flags = flags;
    m_handle = CreateFileW(
            (LPCWSTR) filePath.utf16(), access, share, nullptr, creation, attr, nullptr);

    return m_handle != INVALID_HANDLE_VALUE;
}

bool Device::close()
{
    bool res = false;
    if (m_handle != INVALID_HANDLE_VALUE) {
        res = CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
    return res;
}

bool Device::cancelIo(IoOverlapped &ov)
{
    return CancelIoEx(m_handle, ov.overlapped());
}

bool Device::ioctl(quint32 code, const IoBuffer &in, const IoBuffer &out, qsizetype *retSize)
{
    if (isOverlapped()) {
        IoOverlapped ov;
        return ioctlStart(ov, code, in, out) && ioctlWait(ov, retSize);
    }

    DWORD size = 0; // lpBytesReturned cannot be nullptr on Win7
    const bool ok =
            DeviceIoControl(m_handle, code, in.data, in.size, out.data, out.size, &size, nullptr);

    if (retSize) {
        *retSize = size;
    }

    return ok;
}

bool Device::ioctlStart(IoOverlapped &ov, quint32 code, const IoBuffer &in, const IoBuffer &out)
{
    ov.reset();

    // lpBytesReturned is unreliable with the OVERLAPPED even when completed synchronously
    DWORD size = 0; // lpBytesReturned cannot be nullptr on Win7
    return DeviceIoControl(
                   m_handle, code, in.data, in.size, out.data, out.size, &size, ov.overlapped())
            || GetLastError() == ERROR_IO_PENDING;
}

bool Device::ioctlWait(IoOverlapped &ov, qsizetype *retSize)
{
    DWORD size = 0;
    const bool ok = GetOverlappedResult(m_handle, ov.overlapped(), &size, /*bWait=*/TRUE);

    if (retSize) {
        *retSize = size;
    }

    return ok;
}
