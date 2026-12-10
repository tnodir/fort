#ifndef CONFAPPMANAGERRPC_H
#define CONFAPPMANAGERRPC_H

#include <conf/confappmanager.h>
#include <control/control_types.h>

class RpcManager;

class ConfAppManagerRpc : public ConfAppManager
{
    Q_OBJECT

public:
    explicit ConfAppManagerRpc(QObject *parent = nullptr);

    bool addOrUpdateAppPath(const QString &appOriginPath, App::Action action) override;

    bool addOrUpdateApp(App &app, bool onlyUpdate = false) override;
    bool updateAppName(qint64 appId, const QString &appName) override;
    bool acceptAppFileChanges(qint64 appId) override;
    bool deleteApps(const QVector<qint64> &appIdList) override;
    bool clearAlerts() override;
    bool purgeApps() override;
    bool updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action) override;
    bool updateAppsTimer(const QVector<qint64> &appIdList, int minutes) override;
    bool updateAppsGroup(const QVector<qint64> &appIdList, quint8 groupId, bool enabled) override;
    bool addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId) override;
    bool updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId) override;
    bool updateAppsBind(const QVector<qint64> &appIdList, quint8 bindId) override;

    bool importAppsBackup(const QString &path) override;

    bool canUpdateDriverConf() const override { return false; }
    bool updateDriverConf(bool onlyFlags = false) override;

    static QVariantList appToVarList(const App &app);
    static App varListToApp(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);

protected:
    void setupConfManager() override { }

    void setupAppEndTimer() override { }
};

#endif // CONFAPPMANAGERRPC_H
