#ifndef CONSOLEOUTPUT_H
#define CONSOLEOUTPUT_H

#include <QFile>
#include <QObject>

#include <util/util_types.h>

class ConsoleOutput
{
public:
    enum OutputType : qint8 {
        OUT_CONSOLE = 0,
        OUT_STDOUT,
        OUT_FILE,
    };

    // Without the file, or when it isn't opened, writes to the standard output or the console
    explicit ConsoleOutput(const QString &filePath = {});

    bool isFileFailed() const { return m_outputType != OUT_FILE && !m_file.fileName().isEmpty(); }

    void write(const QString &line);
    void write(const QStringList &lines, char sep = ' ');

    static bool hasConsoleOutput();

    static bool attachConsole(quint32 processId = -1);
    static bool freeConsole();

    static bool showConsole(bool visible);
    static void writeToConsole(const QString &line);

private:
    bool openFile();

    void setupStdHandles();
    void openStdOutput();

    void writeToStdOut(const QString &line);

private:
    OutputType m_outputType = OUT_CONSOLE;

    quintptr m_hStdOut = 0;

    QFile m_file;
};

#endif // CONSOLEOUTPUT_H
