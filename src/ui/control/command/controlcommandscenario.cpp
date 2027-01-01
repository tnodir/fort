#include "controlcommandscenario.h"

#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <conf/scenario.h>
#include <fortglobal.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum ScenarioAction : qint8 {
    ScenarioActionInvalid = -1,
    ScenarioActionList = 0,
    ScenarioActionReport,
    ScenarioActionSwitch,
    ScenarioActionAdd,
    ScenarioActionSet,
    ScenarioActionDel,
};

ScenarioAction scenarioActionByText(const QString &commandText)
{
    // Sync with enum ScenarioAction
    static const QStringList names = { "list", "report", "switch", "add", "set", "del" };

    return ScenarioAction(names.indexOf(commandText));
}

int scenarioActionArgsCount(ScenarioAction scenarioAction)
{
    switch (scenarioAction) {
    case ScenarioActionList:
    case ScenarioActionReport:
        return 1;
    case ScenarioActionSet:
        return 3; // with the fields' arguments
    default:
        return 2;
    }
}

QVariantMap scenarioFields(const Scenario &scenario, const FirewallConf &conf)
{
    return {
        { "filterMode", ControlCommandUtil::filterModeNames().value(conf.filterMode()) },
        { "block", ControlCommandUtil::blockTrafficNames().value(conf.blockTrafficIndex()) },
        { "filterLocals", conf.filterLocals() },
        { "filterLocalNet", conf.filterLocalNet() },
        { "speedLimiterEnabled", conf.speedLimiterEnabled() },
        { "proxyEnabled", conf.proxyEnabled() },
        { "allPrograms", scenario.defaultProxy.allPrograms },
        { "proxy", QVariant::fromValue(scenario.defaultProxy.proxyId) },
        { "groups", ControlCommandUtil::maskIds(scenario.groupsOnMask) },
        { "name", scenario.name },
        { "notes", scenario.notes },
    };
}

bool fillScenarioName(ProcessCommandResult &r, Scenario &scenario, const QString &name)
{
    if (name.isEmpty() && scenario.scenarioId != Scenario::DefaultId) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("name", name));
    }

    scenario.name = name;

    return true;
}

bool isScenarioProxyIdValid(const Scenario &scenario, uint proxyId)
{
    // The field not given keeps its id, even of a missing Proxy
    if (proxyId == 0 || proxyId == scenario.defaultProxy.proxyId)
        return true;

    return ControlCommandUtil::proxyExists(proxyId);
}

bool fillScenarioProxy(ProcessCommandResult &r, Scenario &scenario, const QVariantMap &fields)
{
    const uint proxyId = fields["proxy"].toUInt();

    if (!isScenarioProxyIdValid(scenario, proxyId)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound,
                QString("Proxy not found: %1").arg(proxyId), "List them: proxy list");
    }

    scenario.defaultProxy = {
        .allPrograms = fields["allPrograms"].toBool(),
        .proxyId = quint8(proxyId),
    };

    return true;
}

bool fillScenarioOptions(ProcessCommandResult &r, Scenario &scenario, const QVariantMap &fields)
{
    if (!fillScenarioName(r, scenario, fields["name"].toString()))
        return false;

    scenario.notes = fields["notes"].toString();
    scenario.groupsOnMask = ControlCommandUtil::idsMask(fields["groups"]);

    return fillScenarioProxy(r, scenario, fields);
}

bool fillScenarioFlags(ProcessCommandResult &r, FirewallConf &conf, const QVariantMap &fields)
{
    const int filterMode = ControlCommandUtil::nameIndex(
            fields, "filterMode", ControlCommandUtil::filterModeNames(), r);
    if (filterMode < 0)
        return false;

    const int blockTrafficIndex = ControlCommandUtil::nameIndex(
            fields, "block", ControlCommandUtil::blockTrafficNames(), r);
    if (blockTrafficIndex < 0)
        return false;

    conf.setFilterMode(FirewallConf::FilterMode(filterMode));
    conf.setBlockTrafficIndex(blockTrafficIndex);
    conf.setFilterLocals(fields["filterLocals"].toBool());
    conf.setFilterLocalNet(fields["filterLocalNet"].toBool());
    conf.setSpeedLimiterEnabled(fields["speedLimiterEnabled"].toBool());
    conf.setProxyEnabled(fields["proxyEnabled"].toBool());

    return true;
}

bool parseScenarioFields(ProcessCommandResult &r, Scenario &scenario, const Scenario &original,
        const QVariantList &args)
{
    FirewallConf conf(original.flags);

    QVariantMap fields = scenarioFields(original, conf);

    scenario = original;

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    if (!fillScenarioOptions(r, scenario, fields) || !fillScenarioFlags(r, conf, fields))
        return false;

    scenario.flags = conf.scenarioFlags();

    return true;
}

QVariantMap scenarioObject(const Scenario &scenario)
{
    const FirewallConf conf(scenario.flags);

    QVariantMap fields = scenarioFields(scenario, conf);
    fields.insert("name", ControlObjectUtil::scenarioName(scenario));
    fields.insert("active", scenario.scenarioId == Fort::conf().scenarioId());
    fields.insert("id", QVariant::fromValue(scenario.scenarioId));

    return fields;
}

bool listScenarios(ProcessCommandResult &r)
{
    return ControlCommandUtil::listObjects(
            r, [](const auto &func) { return confScenarioManager()->walkScenarios(func); },
            scenarioObject);
}

bool reportActiveScenario(ProcessCommandResult &r)
{
    Scenario scenario;

    if (!confScenarioManager()->loadScenarioById(scenario, Fort::conf().scenarioId())) {
        ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotFound, "Scenario not found", "List them: scenario list");
        return true;
    }

    return ControlCommandUtil::setObjectResult(r, scenarioObject(scenario));
}

bool addScenario(ProcessCommandResult &r, const QVariantList &args)
{
    Scenario original = confScenarioManager()->newScenario();
    original.name = args.value(1).toString();

    Scenario scenario;
    if (!parseScenarioFields(r, scenario, original, args))
        return false;

    if (!confScenarioManager()->addScenario(scenario)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "Cannot add the Scenario");
    }

    return ControlCommandUtil::setIdResult(r, scenario.scenarioId);
}

bool setScenario(ProcessCommandResult &r, const Scenario &original, const QVariantList &args)
{
    Scenario scenario;
    if (!parseScenarioFields(r, scenario, original, args))
        return false;

    return ControlCommandUtil::checkActionResult(r,
            confScenarioManager()->updateScenario(scenario, original),
            "Cannot change the Scenario");
}

bool switchScenario(ProcessCommandResult &r, const Scenario &scenario)
{
    return ControlCommandUtil::checkActionResult(r,
            confScenarioManager()->switchScenario(scenario.scenarioId),
            "Cannot switch the Scenario");
}

bool deleteScenario(ProcessCommandResult &r, const Scenario &scenario)
{
    if (scenario.scenarioId == Scenario::DefaultId) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "The default Scenario cannot be deleted");
    }

    return ControlCommandUtil::checkActionResult(r,
            confScenarioManager()->deleteScenario(scenario.scenarioId),
            "Cannot delete the Scenario");
}

bool loadScenarioByArg(ProcessCommandResult &r, Scenario &scenario, const QVariantList &args)
{
    return ControlObjectUtil::loadObject(
            ControlObjectUtil::ObjectScenario, args.value(1).toString(),
            [&](int id) { return confScenarioManager()->loadScenarioById(scenario, id); }, r);
}

bool processSavedScenarioAction(
        ProcessCommandResult &r, ScenarioAction scenarioAction, const QVariantList &args)
{
    Scenario scenario;

    if (!loadScenarioByArg(r, scenario, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    switch (scenarioAction) {
    case ScenarioActionSet:
        return setScenario(r, scenario, args);
    case ScenarioActionDel:
        return deleteScenario(r, scenario);
    default:
        return switchScenario(r, scenario);
    }
}

}

ControlCommandHelp ControlCommandScenario::help() const
{
    return {
        .summary = "Manage the Scenarios: the settings switched at once",
        .usages = { "scenario list", "scenario report", "scenario switch|del <scenario>",
                "scenario add <scenario-name> [<key>=<value>...]",
                "scenario set <scenario> <key>=<value>..." },
        .notes = { "<scenario>: its id or unique name, as <proxy> and <group>",
                "<key>: filterMode (learn|ask|block|allow|ignore), block "
                "(no|inet|lan|inet-lan|all), filterLocals, filterLocalNet, speedLimiterEnabled, "
                "proxyEnabled, proxy (<proxy>, 0 is off), allPrograms, groups "
                "(<group>,...), name, notes" },
    };
}

bool ControlCommandScenario::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const ScenarioAction scenarioAction = scenarioActionByText(args.value(0).toString());

    if (scenarioAction == ScenarioActionInvalid
            || args.size() < scenarioActionArgsCount(scenarioAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandScenario::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ScenarioAction scenarioAction = scenarioActionByText(p.args.value(0).toString());

    switch (scenarioAction) {
    case ScenarioActionList:
        return listScenarios(r);
    case ScenarioActionReport:
        return reportActiveScenario(r);
    case ScenarioActionAdd:
        return addScenario(r, p.args);
    default:
        return processSavedScenarioAction(r, scenarioAction, p.args);
    }
}

bool ControlCommandScenario::isReadOnly(const QVariantList &args) const
{
    const ScenarioAction scenarioAction = scenarioActionByText(args.value(0).toString());

    return scenarioAction == ScenarioActionList || scenarioAction == ScenarioActionReport;
}
