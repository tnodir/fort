#include "controlcommandfiltermode.h"

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

using namespace Fort;

namespace {

QStringList filterModeNames()
{
    // Sync with enum FirewallConf::FilterMode
    return { "learn", "ask", "block", "allow", "ignore" };
}

FirewallConf::FilterMode filterModeByText(const QString &commandText, bool &report)
{
    if (commandText == "learn")
        return FirewallConf::ModeAutoLearn;

    if (commandText == "ask")
        return FirewallConf::ModeAskToConnect;

    if (commandText == "block")
        return FirewallConf::ModeBlockAll;

    if (commandText == "allow")
        return FirewallConf::ModeAllowAll;

    if (commandText == "ignore")
        return FirewallConf::ModeIgnore;

    if (commandText == "report") {
        report = true;
    }

    return FirewallConf::ModeInvalid;
}

bool reportCommandFilterMode(ProcessCommandResult &r, const FirewallConf &conf)
{
    const auto filterMode = conf.filterMode();

    r.commandResult = Control::CommandResult(Control::CommandResultBase + filterMode);

    r.errorMessage = filterModeNames().value(filterMode);

    return true;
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

    return confManager->saveFlags();
}

}

bool ControlCommandFilterMode::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const FirewallConf::FilterMode filterMode = filterModeByText(args.value(0).toString(), report);

    if (filterMode == FirewallConf::ModeInvalid && !report) {
        r.errorMessage = "Usage: filter-mode learn|ask|block|allow|ignore|report";
        return false;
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
