#ifndef CONTROLHELPUTIL_H
#define CONTROLHELPUTIL_H

#include <QStringList>

#include <control/control_types.h>

// The help command, run by the client without the running instance
class ControlHelpUtil
{
public:
    // The commands' list, else the help of the argument's command or topic
    static bool processCommand(const QStringList &args, ProcessCommandResult &r);

    static bool setUnknownCommandResult(ProcessCommandResult &r, const QString &controlCommand);

    // The text of the Markdown's "## " section with its heading, empty when not found
    static QString sectionText(const QString &text, const QString &heading);
};

#endif // CONTROLHELPUTIL_H
