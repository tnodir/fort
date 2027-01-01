#include "controlcommandblock.h"

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

FirewallConf::BlockTrafficType blockActionByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return FirewallConf::BlockTrafficType(
            ControlCommandUtil::blockTrafficNames().indexOf(commandText));
}

bool reportCommandBlock(ProcessCommandResult &r, const FirewallConf &conf)
{
    const int blockTrafficIndex = conf.blockTrafficIndex();

    return ControlCommandUtil::setReportResult(
            r, blockTrafficIndex, ControlCommandUtil::blockTrafficNames().value(blockTrafficIndex));
}

bool processCommandBlockAction(
        ProcessCommandResult &r, FirewallConf::BlockTrafficType blockAction, bool report)
{
    auto confManager = Fort::confManager();

    auto &conf = confManager->conf();

    if (report) {
        return reportCommandBlock(r, conf);
    }

    conf.setBlockTrafficIndex(blockAction);

    return ControlCommandUtil::checkActionResult(
            r, confManager->saveFlags(), "Cannot save the settings");
}

}

ControlCommandHelp ControlCommandBlock::help() const
{
    return {
        .summary = "Block the traffic of all programs",
        .usages = { "block no|inet|lan|inet-lan|all|report" },
    };
}

bool ControlCommandBlock::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const FirewallConf::BlockTrafficType blockAction =
            blockActionByText(args.value(0).toString(), report);

    if (blockAction == FirewallConf::BlockTrafficInvalid && !report) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandBlock::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const FirewallConf::BlockTrafficType blockAction =
            blockActionByText(p.args.value(0).toString(), report);

    return processCommandBlockAction(r, blockAction, report);
}

bool ControlCommandBlock::isReadOnly(const QVariantList &args) const
{
    return isReportAction(args);
}
