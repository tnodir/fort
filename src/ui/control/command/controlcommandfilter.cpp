#include "controlcommandfilter.h"

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

enum FilterAction : qint8 {
    FilterActionInvalid = -1,
    FilterActionOn = 0,
    FilterActionOff,
};

FilterAction filterActionByText(const QString &commandText, bool &report)
{
    if (commandText == "on")
        return FilterActionOn;

    if (commandText == "off")
        return FilterActionOff;

    if (commandText == "report") {
        report = true;
    }

    return FilterActionInvalid;
}

bool reportCommandFilter(ProcessCommandResult &r, const FirewallConf &conf)
{
    const bool filterEnabled = conf.filterEnabled();

    const FilterAction filterAction = filterEnabled ? FilterActionOn : FilterActionOff;

    return ControlCommandUtil::setReportResult(r, filterAction, filterEnabled ? "on" : "off");
}

bool processCommandFilterAction(ProcessCommandResult &r, FilterAction filterAction, bool report)
{
    auto confManager = Fort::confManager();

    auto &conf = confManager->conf();

    if (report) {
        return reportCommandFilter(r, conf);
    }

    conf.setFilterEnabled(filterAction == FilterActionOn);

    return ControlCommandUtil::checkActionResult(
            r, confManager->saveFlags(), "Cannot save the settings");
}

}

ControlCommandHelp ControlCommandFilter::help() const
{
    return {
        .summary = "Turn the filter on or off",
        .usages = { "filter on|off|report" },
    };
}

bool ControlCommandFilter::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const FilterAction filterAction = filterActionByText(args.value(0).toString(), report);

    if (filterAction == FilterActionInvalid && !report) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandFilter::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const FilterAction filterAction = filterActionByText(p.args.value(0).toString(), report);

    return processCommandFilterAction(r, filterAction, report);
}

bool ControlCommandFilter::isReadOnly(const QVariantList &args) const
{
    return isReportAction(args);
}
