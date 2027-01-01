#include "controlcommandgraph.h"

#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

ControlCommandHelp ControlCommandGraph::help() const
{
    return {
        .summary = "Show or hide the traffic graph",
        .usages = { "graph show|hide|switch" },
    };
}

bool ControlCommandGraph::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    static const QStringList actions = { "show", "hide", "switch" };

    if (actions.contains(args.value(0).toString()))
        return true;

    return setUsageResult(r);
}

bool ControlCommandGraph::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/) const
{
    const auto commandText = p.args.value(0).toString();

    if (commandText == "show") {
        return windowManager()->setGraphWindowVisible(true);
    }

    if (commandText == "hide") {
        return windowManager()->setGraphWindowVisible(false);
    }

    return windowManager()->setGraphWindowVisible();
}
