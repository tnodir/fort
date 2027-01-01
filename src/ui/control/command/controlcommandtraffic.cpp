#include "controlcommandtraffic.h"

#include <fortglobal.h>
#include <stat/statmanager.h>
#include <stat/statsql.h>
#include <util/fileutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

bool getAppTraffic(ProcessCommandResult &r, const QVariantList &args)
{
    auto statManager = Fort::statManager();

    const qint64 appId = statManager->getAppId(FileUtil::normalizePath(args.value(1).toString()));
    if (appId < 0) {
        ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound, "App not found");
        return true;
    }

    statManager->flushMasterTraffic();

    // The total's time is any non-zero
    const TrafBytes bytes = statManager->getTraffic(
            StatSql::sqlSelectTrafAppTotal, /*trafTime=*/1, { .appId = appId });

    return ControlCommandUtil::setObjectResult(
            r, { { "in", bytes.inBytes }, { "out", bytes.outBytes } });
}

}

ControlCommandHelp ControlCommandTraffic::help() const
{
    return {
        .summary = "Show a program's traffic",
        .usages = { "traffic get <app-path>" },
        .notes = { "The result is in bytes" },
    };
}

bool ControlCommandTraffic::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() != "get" || args.size() < 2) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandTraffic::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return getAppTraffic(r, p.args);
}

bool ControlCommandTraffic::isReadOnly(const QVariantList & /*args*/) const
{
    return true;
}
