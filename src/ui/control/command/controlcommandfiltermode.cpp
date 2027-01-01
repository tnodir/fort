#include "controlcommandfiltermode.h"

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

FirewallConf::FilterMode filterModeByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return FirewallConf::FilterMode(ControlCommandUtil::filterModeNames().indexOf(commandText));
}

bool reportCommandFilterMode(ProcessCommandResult &r, const FirewallConf &conf)
{
    const auto filterMode = conf.filterMode();

    return ControlCommandUtil::setReportResult(
            r, filterMode, ControlCommandUtil::filterModeNames().value(filterMode));
}

bool processCommandFilterModeAction(
        ProcessCommandResult &r, FirewallConf::FilterMode filterMode, bool report)
{
    auto confManager = Fort::confManager();

    auto &conf = confManager->conf();

    if (report) {
        return reportCommandFilterMode(r, conf);
    }

    conf.setFilterMode(filterMode);

    return ControlCommandUtil::checkActionResult(
            r, confManager->saveFlags(), "Cannot save the settings");
}

}

ControlCommandHelp ControlCommandFilterMode::help() const
{
    return {
        .summary = "Switch the filter mode",
        .usages = { "filter-mode learn|ask|block|allow|ignore|report" },
    };
}

bool ControlCommandFilterMode::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const FirewallConf::FilterMode filterMode = filterModeByText(args.value(0).toString(), report);

    if (filterMode == FirewallConf::ModeInvalid && !report) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandFilterMode::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const FirewallConf::FilterMode filterMode =
            filterModeByText(p.args.value(0).toString(), report);

    return processCommandFilterModeAction(r, filterMode, report);
}

bool ControlCommandFilterMode::isReadOnly(const QVariantList &args) const
{
    return isReportAction(args);
}
