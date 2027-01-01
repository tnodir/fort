#ifndef CONTROLCOMMANDHELP_H
#define CONTROLCOMMANDHELP_H

#include <QStringList>

// The command's help, its usage is shown for the invalid arguments too
struct ControlCommandHelp
{
    const char *summary = "";
    QStringList usages; // by the command's actions
    QStringList notes; // about the arguments

    QString usageText() const;
};

#endif // CONTROLCOMMANDHELP_H
