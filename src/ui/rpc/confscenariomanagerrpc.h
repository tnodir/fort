#ifndef CONFSCENARIOMANAGERRPC_H
#define CONFSCENARIOMANAGERRPC_H

#include <conf/confscenariomanager.h>
#include <control/control_types.h>

class RpcManager;

class ConfScenarioManagerRpc : public ConfScenarioManager
{
    Q_OBJECT

public:
    explicit ConfScenarioManagerRpc(QObject *parent = nullptr);

    bool addScenario(Scenario &scenario) override;
    bool updateScenario(const Scenario &scenario, const Scenario &original) override;
    bool deleteScenario(quint8 scenarioId) override;
    bool switchScenario(quint8 scenarioId) override;

    static QVariantList scenarioToVarList(const Scenario &scenario);
    static Scenario varListToScenario(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
};

#endif // CONFSCENARIOMANAGERRPC_H
