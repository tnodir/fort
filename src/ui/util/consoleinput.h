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
};

#endif // CONSOLEINPUT_H
