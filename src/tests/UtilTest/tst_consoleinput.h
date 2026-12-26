#pragma once

#include <googletest.h>

#include <util/consoleinput.h>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

class ConsoleInputTest : public Test
{
protected:
    // By a pipe closed after the data
    static bool readLine(const QByteArray &data, QString &line);
};

bool ConsoleInputTest::readLine(const QByteArray &data, QString &line)
{
    HANDLE readHandle, writeHandle;
    if (!CreatePipe(&readHandle, &writeHandle, nullptr, 64 * 1024))
        return false;

    DWORD nw;
    WriteFile(writeHandle, data.constData(), data.size(), &nw, nullptr);
    CloseHandle(writeHandle);

    const bool ok = ConsoleInput::readLine(readHandle, line);
    CloseHandle(readHandle);

    return ok;
}

TEST_F(ConsoleInputTest, firstLine)
{
    const QString password = QString::fromUtf8("p\xC3\xA4ss w\xD0\xBErd ");
    const QByteArray data = password.toUtf8();

    for (const QByteArray &text : { data, data + '\n', data + "\r\n", data + "\r\nnext\r\n",
                 "\xEF\xBB\xBF" + data + "\r\n" }) {
        QString line;
        ASSERT_TRUE(readLine(text, line)) << text.toHex().constData();
        ASSERT_EQ(line, password) << text.toHex().constData();
    }
}

TEST_F(ConsoleInputTest, emptyLine)
{
    for (const QByteArray &text : { "", "\n", "\r\nnext\r\n" }) {
        QString line;
        ASSERT_TRUE(readLine(text, line));
        ASSERT_TRUE(line.isEmpty());
    }
}

TEST_F(ConsoleInputTest, tooLongLine)
{
    QString line;
    ASSERT_FALSE(readLine(QByteArray(32 * 1024, 'a'), line));
    ASSERT_TRUE(line.isEmpty());
}

TEST_F(ConsoleInputTest, notRedirected)
{
    QString line;
    ASSERT_FALSE(ConsoleInput::readLine(nullptr, line));

    // A character device, as the console
    const HANDLE handle = CreateFileW(L"NUL", GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(handle, INVALID_HANDLE_VALUE);
    ASSERT_FALSE(ConsoleInput::readLine(handle, line));
    CloseHandle(handle);
}
