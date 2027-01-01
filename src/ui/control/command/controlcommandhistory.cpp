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
    return ControlCommandUtil::checkActionResult(
            r, connTrafManager()->clearHistory(), "Cannot clear the history");
}

bool clearAppHistory(ProcessCommandResult &r, const QString &appPath)
{
    return ControlCommandUtil::checkActionResult(r,
            connTrafManager()->clearAppHistory(FileUtil::normalizePath(appPath)),
            "Cannot clear the program's history, or it has none");
}

}

ControlCommandHelp ControlCommandHistory::help() const
{
    return {
        .summary = "Clear the Connections History",
        .usages = { "history clear <app-path>|all" },
    };
}

bool ControlCommandHistory::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() != "clear" || args.value(1).toString().trimmed().isEmpty()) {
        return setUsageResult(r);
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
