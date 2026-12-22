#include "controlcommandgraph.h"

#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

bool ControlCommandGraph::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    static const QStringList actions = { "show", "hide", "switch" };

    if (actions.contains(args.value(0).toString()))
        return true;

    r.errorMessage = "Usage: graph show|hide|switch";
    return false;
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
