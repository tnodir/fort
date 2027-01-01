#include "controlcommandmain.h"

#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "controlcommandutil.h"

using namespace Fort;

ControlCommandHelp ControlCommandMain::help() const
{
    return {
        .summary = "Show the main window",
        .usages = { "home show" },
    };
}

bool ControlCommandMain::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() == "show")
        return true;

    return setUsageResult(r);
}

bool ControlCommandMain::processCommand(
        const ProcessCommandArgs & /*p*/, ProcessCommandResult &r) const
{
    return ControlCommandUtil::checkActionResult(
            r, windowManager()->exposeMainWindow(), "Cannot show the window");
}
