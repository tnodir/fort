#include "controlcommandconf.h"

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

enum ConfAction : quint32 {
    ConfActionNone = 0,
    ConfActionUpdateDriver = (1 << 0),
    ConfActionSet = (1 << 1),
    ConfActionGet = (1 << 2),
};

ConfAction confActionByText(const QString &commandText)
{
    if (commandText == "update-driver")
        return ConfActionUpdateDriver;

    if (commandText == "set")
        return ConfActionSet;

    if (commandText == "get")
        return ConfActionGet;

    return ConfActionNone;
}

bool setConfFlags(ProcessCommandResult &r, const QVariantList &args)
{
    auto confManager = Fort::confManager();

    auto &conf = confManager->conf();

    QVariantMap flags = conf.flagsToVariant().toMap();

    // Changed by ConfScenarioManager only, with the Scenario's values
    const QVariant scenarioId = flags.take("scenarioId");

    if (!ControlCommandUtil::parseFieldArgs(args, 1, flags, r))
        return false;

    flags.insert("scenarioId", scenarioId);

    conf.flagsFromVariant(flags);

    return ControlCommandUtil::checkActionResult(
            r, confManager->saveFlags(), "Cannot save the settings");
}

bool getConfFlags(ProcessCommandResult &r)
{
    const auto &conf = confManager()->conf();

    return ControlCommandUtil::setObjectResult(r, conf.flagsToVariant().toMap());
}

bool processCommandConfAction(
        ProcessCommandResult &r, const QVariantList &args, ConfAction confAction)
{
    switch (confAction) {
    case ConfActionUpdateDriver: {
        return ControlCommandUtil::checkActionResult(
                r, confAppManager()->updateDriverConf(), "Cannot update the driver's settings");
    }
    case ConfActionSet: {
        return setConfFlags(r, args);
    }
    case ConfActionGet: {
        return getConfFlags(r);
    }
    default:
        return false;
    }
}

}

ControlCommandHelp ControlCommandConf::help() const
{
    return {
        .summary = "Read or change the settings, update the driver's ones",
        .usages = { "conf get", "conf set <key>=<value>...", "conf update-driver" },
        .notes = { "<key>: as printed by conf get, except scenarioId" },
    };
}

bool ControlCommandConf::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const ConfAction confAction = confActionByText(args.value(0).toString());

    const bool isSetEmpty = (confAction == ConfActionSet && args.size() < 2);
    if (confAction == ConfActionNone || isSetEmpty) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandConf::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ConfAction confAction = confActionByText(p.args.value(0).toString());

    return processCommandConfAction(r, p.args, confAction);
}

bool ControlCommandConf::isReadOnly(const QVariantList &args) const
{
    return confActionByText(args.value(0).toString()) == ConfActionGet;
}
