#include "controlcommandhelp.h"

QString ControlCommandHelp::usageText() const
{
    const QStringList lines = QStringList { usages.join("\n       ") } + notes;

    return "Usage: " + lines.join('\n');
}
