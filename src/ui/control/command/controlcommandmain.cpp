#include "controlcommandmain.h"

#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "controlcommandutil.h"

using namespace Fort;

bool ControlCommandMain::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() == "show")
        return true;

    r.errorMessage = "Usage: home show";
    return false;
}

bool ControlCommandMain::processCommand(
        const ProcessCommandArgs & /*p*/, ProcessCommandResult &r) const
{
    return ControlCommandUtil::checkActionResult(
            r, windowManager()->exposeMainWindow(), "Cannot show the window");
}
