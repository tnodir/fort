#include "consoleoutput.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <util/osutil.h>

namespace {

BOOL WINAPI consoleCtrlHandler(DWORD /*ctrlType*/)
{
    OsUtil::quit("console control");

    Sleep(100); // Let the process exit gracefully
    return TRUE;
}

}

ConsoleOutput::ConsoleOutput(const QString &filePath) : m_file(filePath)
{
    if (openFile())
        return;

    setupStdHandles();
    openStdOutput();
}

bool ConsoleOutput::openFile()
{
    if (m_file.fileName().isEmpty())
        return false;

    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    m_outputType = OUT_FILE;

    return true;
}

void ConsoleOutput::setupStdHandles()
{
    const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);

    // Windows 7 gives the caller's console handle, unusable before the console's attaching
    if (GetFileType(handle) == FILE_TYPE_UNKNOWN)
        return;

    DWORD mode;
    if (!GetConsoleMode(handle, &mode)) {
        m_hStdOut = quintptr(handle);
    }
}

void ConsoleOutput::openStdOutput()
{
    if (m_hStdOut != 0) {
        m_outputType = OUT_STDOUT;
        return;
    }

    attachConsole();
}

void ConsoleOutput::write(const QString &line)
{
    switch (m_outputType) {
    case OUT_CONSOLE: {
        writeToConsole(line);
    } break;
    case OUT_STDOUT: {
        writeToStdOut(line);
    } break;
    case OUT_FILE: {
        m_file.write(line.toUtf8());
    } break;
    }
}

void ConsoleOutput::write(const QStringList &lines, char sep)
{
    if (lines.isEmpty())
        return;

    write(lines.join(sep) + '\n');
}

bool ConsoleOutput::hasConsoleOutput()
{
    // As QCommandLineParser checks before printing instead of showing a message box
    if (GetConsoleWindow())
        return true;

    STARTUPINFOW startupInfo;
    startupInfo.cb = sizeof(STARTUPINFOW);
    GetStartupInfoW(&startupInfo);

    return (startupInfo.dwFlags & STARTF_USESTDHANDLES) != 0;
}

bool ConsoleOutput::attachConsole(quint32 processId)
{
    return AttachConsole(processId);
}

bool ConsoleOutput::freeConsole()
{
    return FreeConsole();
}

bool ConsoleOutput::showConsole(bool visible)
{
    // Close the console window
    if (!visible) {
        FreeConsole();
        return true;
    }

    // Show the console window
    if (!AllocConsole())
        return false;

    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);

    // Disable close button of console window
    {
        const HMENU hMenu = GetSystemMenu(GetConsoleWindow(), false);
        DeleteMenu(hMenu, SC_CLOSE, MF_BYCOMMAND);
    }

    return true;
}

void ConsoleOutput::writeToConsole(const QString &line)
{
    // Windows 7 doesn't set the standard handles on attaching, when they are given by the caller
    const HANDLE handle = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return;

    DWORD nw;
    WriteConsoleW(handle, line.utf16(), line.size(), &nw, nullptr);

    CloseHandle(handle);
}

void ConsoleOutput::writeToStdOut(const QString &line)
{
    const auto buf = line.toUtf8();

    DWORD nw;
    WriteFile(HANDLE(m_hStdOut), buf.data(), buf.size(), &nw, nullptr);
}
