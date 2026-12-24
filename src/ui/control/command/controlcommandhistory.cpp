#include "controlcommandhistory.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <stat/conntrafmanager.h>
#include <util/fileutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

bool clearHistory(ProcessCommandResult &r)
{
    if (!connTrafManager()->clearHistory()) {
        r.errorMessage = "Cannot clear the history";
        return false;
    }

    return true;
}

bool clearAppHistory(ProcessCommandResult &r, const QString &appPath)
{
    if (!connTrafManager()->clearAppHistory(FileUtil::normalizePath(appPath))) {
        r.errorMessage = "Cannot clear the program's history, or it has none";
        return false;
    }

    return true;
}

}

bool ControlCommandHistory::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() != "clear" || args.value(1).toString().trimmed().isEmpty()) {
        r.errorMessage = "Usage: history clear <app-path>|all";
        return false;
    }

    return true;
}

bool ControlCommandHistory::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const QString appPath = p.args.value(1).toString();

    return (appPath == "all") ? clearHistory(r) : clearAppHistory(r, appPath);
}

int ControlCommandHistory::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return ControlWorker::clearWaitMsecs;
}
