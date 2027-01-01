#include "controlruletextutil.h"

#include <common/fortconf.h>

#include <util/apptranslator.h>
#include <util/conf/confbuffer.h>
#include <util/conf/ruletextparser.h>

#include "controlcommandutil.h"

namespace {

struct FilterExample
{
    qint8 type;
    const char *text;
};

inline constexpr FilterExample filterExamples[] = {
    { FORT_RULE_FILTER_TYPE_PORT, "port(80, 8000-8080)" },
    { FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, "local_ip(192.168.1.0/24)" },
    { FORT_RULE_FILTER_TYPE_LOCAL_PORT, "local_port(3389)" },
    { FORT_RULE_FILTER_TYPE_PROTOCOL, "proto(tcp, udp)" },
    { FORT_RULE_FILTER_TYPE_IP_VERSION, "ip_ver(4)" },
    { FORT_RULE_FILTER_TYPE_DIRECTION, "dir(in)" },
    { FORT_RULE_FILTER_TYPE_ZONES, "zones(ACCEPTED)" },
    { FORT_RULE_FILTER_TYPE_HOST, "host(example.com, *.example.com)" },
    { FORT_RULE_FILTER_TYPE_AREA, "area(inet)" },
    { FORT_RULE_FILTER_TYPE_PROFILE, "profile(public)" },
    { FORT_RULE_FILTER_TYPE_ACTION, "1.1.1.1:act(block)" },
    { FORT_RULE_FILTER_TYPE_OPTION, "1.1.1.1:opt(log)" },
    { FORT_RULE_FILTER_TYPE_COUNTRY, "country(de, fr)" },
    { FORT_RULE_FILTER_TYPE_PATH, "path(\"C:\\Program Files\\**\")" },
    { FORT_RULE_FILTER_TYPE_PORT_TCP, "tcp(443)" },
    { FORT_RULE_FILTER_TYPE_PORT_UDP, "udp(53)" },
};

const char *filterExample(qint8 filterType)
{
    for (const auto &example : filterExamples) {
        if (example.type == filterType)
            return example.text;
    }

    return "10.0.0.0/8:tcp(80, 443)";
}

}

bool ControlRuleTextUtil::validateRuleText(ProcessCommandResult &r, const QString &ruleText)
{
    if (ruleText.isEmpty())
        return true;

    const AppTranslator::SourceTextScope sourceTextScope;

    ConfBuffer confBuf;
    if (confBuf.validateRuleText(ruleText))
        return true;

    const RuleTextError &error = confBuf.ruleTextError();

    return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
            errorText(error, ruleText), errorHint(error.filterType));
}

QString ControlRuleTextUtil::errorText(const RuleTextError &error, const QString &ruleText)
{
    if (error.pos < 0) {
        return error.message;
    }

    const QStringView textBefore = QStringView(ruleText).left(error.pos);

    const qsizetype lineNo = textBefore.count('\n') + 1;
    const qsizetype column = error.pos - textBefore.lastIndexOf('\n'); // -1 in the first line

    return QString("Line %1, column %2: %3")
            .arg(QString::number(lineNo), QString::number(column), error.message);
}

QString ControlRuleTextUtil::errorHint(qint8 filterType)
{
    if (filterType == FORT_RULE_FILTER_TYPE_INVALID) {
        return "Filters: " + RuleTextParser::filterNames().join(", ");
    }

    return QString("Example: ") + filterExample(filterType);
}
