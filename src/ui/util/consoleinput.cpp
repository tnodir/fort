#include "consoleinput.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

namespace {

inline constexpr int lineMaxSize = 4 * 1024;

bool isRedirected(HANDLE handle)
{
    const DWORD fileType = GetFileType(handle);

    return fileType == FILE_TYPE_PIPE || fileType == FILE_TYPE_DISK;
}

bool readLineChar(HANDLE handle, char &c)
{
    DWORD nr;
    if (!ReadFile(handle, &c, 1, &nr, nullptr) || nr == 0)
        return false;

    return c != '\n';
}

}

bool ConsoleInput::readLine(QString &line)
{
    return readLine(GetStdHandle(STD_INPUT_HANDLE), line);
}

bool ConsoleInput::readLine(void *handle, QString &line)
{
    if (!isRedirected(handle))
        return false;

    QByteArray data;
    char c;

    while (readLineChar(handle, c)) {
        if (data.size() >= lineMaxSize)
            return false;

        data.append(c);
    }

    if (data.endsWith('\r')) {
        data.chop(1);
    }

    line = QString::fromUtf8(data); // skips the BOM

    return true;
}
