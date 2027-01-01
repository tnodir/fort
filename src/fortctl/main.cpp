#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <string>

namespace {

// As of the FortFirewall.exe's failed control command
inline constexpr int exitCodeError = 2;

inline constexpr wchar_t programName[] = L"FortFirewall.exe";

int showError(const wchar_t *text)
{
    const DWORD errorCode = GetLastError();

    fwprintf(stderr, L"%s: error %lu\n", text, errorCode);

    return exitCodeError;
}

std::wstring programPath()
{
    std::wstring path(MAX_PATH, L'\0');

    DWORD size;
    while ((size = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()))) == path.size()) {
        path.resize(path.size() * 2);
    }

    path.resize(size);
    path.resize(path.rfind(L'\\') + 1);

    return path + programName;
}

// The command line after the program's name, as is: its quotes and backslashes aren't parsed
const wchar_t *commandArgs()
{
    const wchar_t *p = GetCommandLineW();

    bool isQuoted = false;
    for (; *p != L'\0' && (isQuoted || (*p != L' ' && *p != L'\t')); ++p) {
        if (*p == L'"') {
            isQuoted = !isQuoted;
        }
    }

    return p + wcsspn(p, L" \t");
}

std::wstring commandLine(const std::wstring &path)
{
    const wchar_t *args = commandArgs();

    return L'"' + path + L"\" -c " + (*args != L'\0' ? args : L"help");
}

// Not the console's one: the windowed program can't use it, but attaches to the console itself
HANDLE redirectedHandle(DWORD handleId)
{
    const HANDLE handle = GetStdHandle(handleId);

    DWORD mode;
    if (handle == INVALID_HANDLE_VALUE || GetConsoleMode(handle, &mode))
        return nullptr;

    SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

    return handle;
}

// The job's processes are terminated with this one, which holds its only handle
void assignKillJob(HANDLE process)
{
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info));

    // Windows 7 has no nested jobs: fails, when this process is in a job already
    AssignProcessToJobObject(job, process);
}

int waitProcess(HANDLE process)
{
    DWORD exitCode = exitCodeError;

    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &exitCode);

    return int(exitCode);
}

}

int wmain()
{
    const std::wstring path = programPath();
    std::wstring command = commandLine(path);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = redirectedHandle(STD_INPUT_HANDLE);
    si.hStdOutput = redirectedHandle(STD_OUTPUT_HANDLE);
    si.hStdError = redirectedHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION pi;
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, /*bInheritHandles=*/TRUE,
                CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
        return showError(L"Cannot start FortFirewall.exe");
    }

    assignKillJob(pi.hProcess);

    ResumeThread(pi.hThread);

    return waitProcess(pi.hProcess);
}
