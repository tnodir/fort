#ifndef CONTROLRULETEXTUTIL_H
#define CONTROLRULETEXTUTIL_H

#include <QString>

#include <control/control_types.h>

struct RuleTextError;

class ControlRuleTextUtil
{
public:
    // The rule's text is valid, else its error's message with the place and an example
    static bool validateRuleText(ProcessCommandResult &r, const QString &ruleText);

    // "Line 2, column 5: Bad Port", without the place for the error of the whole text
    static QString errorText(const RuleTextError &error, const QString &ruleText);

    // A valid filter of the type, else the filters' names
    static QString errorHint(qint8 filterType);
};

#endif // CONTROLRULETEXTUTIL_H
