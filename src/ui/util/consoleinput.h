#ifndef CONSOLEINPUT_H
#define CONSOLEINPUT_H

#include <QString>

class ConsoleInput
{
public:
    // The first line of the standard input, only when it is redirected:
    // a windowed program can't share the console's input with its shell
    static bool readLine(QString &line);
    static bool readLine(void *handle, QString &line);

    // The rest of the redirected standard input
    static bool readAll(QString &text);
    static bool readAll(void *handle, QString &text);
};

#endif // CONSOLEINPUT_H
