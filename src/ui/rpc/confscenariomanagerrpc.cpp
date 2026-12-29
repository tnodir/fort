#include "confscenariomanagerrpc.h"

#include <conf/scenario.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processConfScenarioManager_addScenario(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Scenario scenario = ConfScenarioManagerRpc::varListToScenario(p.args);

    const bool ok = confScenarioManager->addScenario(scenario);
    r.args = { scenario.scenarioId };
    return ok;
}

bool processConfScenarioManager_updateScenario(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confScenarioManager->updateScenario(
            ConfScenarioManagerRpc::varListToScenario(p.args.value(0).toList()),
            ConfScenarioManagerRpc::varListToScenario(p.args.value(1).toList()));
}

bool processConfScenarioManager_deleteScenario(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confScenarioManager->deleteScenario(p.args.value(0).toUInt());
}

bool processConfScenarioManager_switchScenario(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confScenarioManager->switchScenario(p.args.value(0).toUInt());
}

using processConfScenarioManager_func = bool (*)(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfScenarioManager_func processConfScenarioManager_funcList[] = {
    &processConfScenarioManager_addScenario, // Rpc_ConfScenarioManager_addScenario,
    &processConfScenarioManager_updateScenario, // Rpc_ConfScenarioManager_updateScenario,
    &processConfScenarioManager_deleteScenario, // Rpc_ConfScenarioManager_deleteScenario,
    &processConfScenarioManager_switchScenario, // Rpc_ConfScenarioManager_switchScenario,
};

inline bool processConfScenarioManagerRpcResult(ConfScenarioManager *confScenarioManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfScenarioManager_func func = RpcManager::getProcessFunc(p.command,
            processConfScenarioManager_funcList, Control::Rpc_ConfScenarioManager_addScenario,
            Control::Rpc_ConfScenarioManager_switchScenario);

    return func ? func(confScenarioManager, p, r) : false;
}

}

ConfScenarioManagerRpc::ConfScenarioManagerRpc(QObject *parent) : ConfScenarioManager(parent) { }

bool ConfScenarioManagerRpc::addScenario(Scenario &scenario)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(Control::Rpc_ConfScenarioManager_addScenario,
                scenarioToVarList(scenario), &resArgs))
        return false;

    scenario.scenarioId = resArgs.value(0).toUInt();

    return true;
}

bool ConfScenarioManagerRpc::updateScenario(const Scenario &scenario, const Scenario &original)
{
    const QVariantList args = { QVariant(scenarioToVarList(scenario)),
        QVariant(scenarioToVarList(original)) };

    return rpcManager()->doOnServer(Control::Rpc_ConfScenarioManager_updateScenario, args);
}

bool ConfScenarioManagerRpc::deleteScenario(quint8 scenarioId)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfScenarioManager_deleteScenario, { scenarioId });
}

bool ConfScenarioManagerRpc::switchScenario(quint8 scenarioId)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfScenarioManager_switchScenario, { scenarioId });
}

QVariantList ConfScenarioManagerRpc::scenarioToVarList(const Scenario &scenario)
{
    return { scenario.scenarioId, scenario.defaultProxy.allPrograms, scenario.defaultProxy.proxyId,
        scenario.groupsOnMask, scenario.name, scenario.notes, scenario.flags };
}

Scenario ConfScenarioManagerRpc::varListToScenario(const QVariantList &v)
{
    Scenario scenario;
    scenario.scenarioId = v.value(0).toUInt();
    scenario.defaultProxy.allPrograms = v.value(1).toBool();
    scenario.defaultProxy.proxyId = v.value(2).toUInt();
    scenario.groupsOnMask = v.value(3).toUInt();
    scenario.name = v.value(4).toString();
    scenario.notes = v.value(5).toString();
    scenario.flags = v.value(6).toMap();
    return scenario;
}

bool ConfScenarioManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confScenarioManager = Fort::confScenarioManager();

    switch (p.command) {
    case Control::Rpc_ConfScenarioManager_scenarioAdded: {
        emit confScenarioManager->scenarioAdded();
        return true;
    }
    case Control::Rpc_ConfScenarioManager_scenarioRemoved: {
        emit confScenarioManager->scenarioRemoved(p.args.value(0).toUInt());
        return true;
    }
    case Control::Rpc_ConfScenarioManager_scenarioUpdated: {
        emit confScenarioManager->scenarioUpdated(p.args.value(0).toUInt());
        return true;
    }
    default: {
        r.ok = processConfScenarioManagerRpcResult(confScenarioManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfScenarioManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confScenarioManager = Fort::confScenarioManager();

    connect(confScenarioManager, &ConfScenarioManager::scenarioAdded, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfScenarioManager_scenarioAdded); });
    connect(confScenarioManager, &ConfScenarioManager::scenarioRemoved, rpcManager,
            [=](quint8 scenarioId) {
                rpcManager->invokeOnClients(
                        Control::Rpc_ConfScenarioManager_scenarioRemoved, { scenarioId });
            });
    connect(confScenarioManager, &ConfScenarioManager::scenarioUpdated, rpcManager,
            [=](quint8 scenarioId) {
                rpcManager->invokeOnClients(
                        Control::Rpc_ConfScenarioManager_scenarioUpdated, { scenarioId });
            });
}
