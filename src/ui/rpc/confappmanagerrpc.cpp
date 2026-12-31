#include "confappmanagerrpc.h"

#include <conf/app.h>
#include <conf/firewallconf.h>
#include <conf/zone.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>
#include <task/taskmanager.h>
#include <util/variantutil.h>

using namespace Fort;

namespace {

// The programs' ids are the first argument
QVariantList appIdListArgs(const QVector<qint64> &appIdList)
{
    QVariantList appIdVarList;
    VariantUtil::vectorToList(appIdList, appIdVarList);

    QVariantList args;
    VariantUtil::addToList(args, QVariant(appIdVarList));
    return args;
}

QVector<qint64> argsAppIdList(const QVariantList &args)
{
    QVector<qint64> appIdList;
    VariantUtil::listToVector(args.value(0).toList(), appIdList);
    return appIdList;
}

QVariantList fileSnapshotToVarList(const AppFileSnapshot &snapshot)
{
    return { snapshot.version, snapshot.signer, snapshot.signerRoot, snapshot.subject,
        snapshot.signStatus, snapshot.hash, snapshot.acceptTime, snapshot.prevVersion,
        snapshot.updateTime };
}

AppFileSnapshot varListToFileSnapshot(const QVariantList &v)
{
    AppFileSnapshot snapshot;
    snapshot.version = v.value(0).toString();
    snapshot.signer = v.value(1).toString();
    snapshot.signerRoot = v.value(2).toString();
    snapshot.subject = v.value(3).toString();
    snapshot.signStatus = v.value(4).toInt();
    snapshot.hash = v.value(5).toByteArray();
    snapshot.acceptTime = v.value(6).toDateTime();
    snapshot.prevVersion = v.value(7).toString();
    snapshot.updateTime = v.value(8).toDateTime();
    return snapshot;
}

bool processConfAppManager_addOrUpdateAppPath(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->addOrUpdateAppPath(
            p.args.value(0).toString(), App::Action(p.args.value(1).toInt()));
}

bool processConfAppManager_addOrUpdateApp(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    App app = ConfAppManagerRpc::varListToApp(p.args.value(0).toList());

    return confAppManager->addOrUpdateApp(app, p.args.value(1).toBool());
}

bool processConfAppManager_updateAppName(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->updateAppName(p.args.value(0).toLongLong(), p.args.value(1).toString());
}

bool processConfAppManager_acceptAppFileChanges(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->acceptAppFileChanges(p.args.value(0).toLongLong());
}

bool processConfAppManager_deleteApps(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->deleteApps(appIdList);
}

bool processConfAppManager_clearAlerts(ConfAppManager *confAppManager,
        const ProcessCommandArgs & /*p*/, ProcessCommandResult & /*r*/)
{
    return confAppManager->clearAlerts();
}

bool processConfAppManager_purgeApps(ConfAppManager *confAppManager,
        const ProcessCommandArgs & /*p*/, ProcessCommandResult & /*r*/)
{
    return confAppManager->purgeApps();
}

bool processConfAppManager_updateAppsBlocked(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->updateAppsBlocked(appIdList, App::Action(p.args.value(1).toInt()));
}

bool processConfAppManager_updateAppsTimer(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->updateAppsTimer(appIdList, p.args.value(1).toInt());
}

bool processConfAppManager_updateAppsGroup(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->updateAppsGroup(
            appIdList, quint8(p.args.value(1).toUInt()), p.args.value(2).toBool());
}

bool processConfAppManager_addAppsRule(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->addAppsRule(appIdList, quint16(p.args.value(1).toUInt()));
}

bool processConfAppManager_updateAppsProxy(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->updateAppsProxy(appIdList, quint8(p.args.value(1).toUInt()));
}

bool processConfAppManager_updateAppsBind(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    const auto appIdList = argsAppIdList(p.args);

    return confAppManager->updateAppsBind(appIdList, quint8(p.args.value(1).toUInt()));
}

bool processConfAppManager_importAppsBackup(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->importAppsBackup(p.args.value(0).toString());
}

bool processConfAppManager_updateDriverConf(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->updateDriverConf(p.args.value(0).toBool());
}

using processConfAppManager_func = bool (*)(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfAppManager_func processConfAppManager_funcList[] = {
    &processConfAppManager_addOrUpdateAppPath, // Rpc_ConfAppManager_addOrUpdateAppPath,
    &processConfAppManager_addOrUpdateApp, // Rpc_ConfAppManager_addOrUpdateApp,
    &processConfAppManager_updateAppName, // Rpc_ConfAppManager_updateAppName,
    &processConfAppManager_acceptAppFileChanges, // Rpc_ConfAppManager_acceptAppFileChanges,
    &processConfAppManager_deleteApps, // Rpc_ConfAppManager_deleteApps,
    &processConfAppManager_clearAlerts, // Rpc_ConfAppManager_clearAlerts,
    &processConfAppManager_purgeApps, // Rpc_ConfAppManager_purgeApps,
    &processConfAppManager_updateAppsBlocked, // Rpc_ConfAppManager_updateAppsBlocked,
    &processConfAppManager_updateAppsTimer, // Rpc_ConfAppManager_updateAppsTimer,
    &processConfAppManager_updateAppsGroup, // Rpc_ConfAppManager_updateAppsGroup,
    &processConfAppManager_addAppsRule, // Rpc_ConfAppManager_addAppsRule,
    &processConfAppManager_updateAppsProxy, // Rpc_ConfAppManager_updateAppsProxy,
    &processConfAppManager_updateAppsBind, // Rpc_ConfAppManager_updateAppsBind,
    &processConfAppManager_importAppsBackup, // Rpc_ConfAppManager_importAppsBackup,
    &processConfAppManager_updateDriverConf, // Rpc_ConfAppManager_updateDriverConf,
};

inline bool processConfAppManagerRpcResult(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfAppManager_func func = RpcManager::getProcessFunc(p.command,
            processConfAppManager_funcList, Control::Rpc_ConfAppManager_addOrUpdateAppPath,
            Control::Rpc_ConfAppManager_updateDriverConf);

    return func ? func(confAppManager, p, r) : false;
}

}

ConfAppManagerRpc::ConfAppManagerRpc(QObject *parent) : ConfAppManager(parent) { }

bool ConfAppManagerRpc::addOrUpdateAppPath(const QString &appOriginPath, App::Action action)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfAppManager_addOrUpdateAppPath, { appOriginPath, int(action) });
}

bool ConfAppManagerRpc::addOrUpdateApp(App &app, bool onlyUpdate)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfAppManager_addOrUpdateApp, { appToVarList(app), onlyUpdate });
}

bool ConfAppManagerRpc::updateAppName(qint64 appId, const QString &appName)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppName, { appId, appName });
}

bool ConfAppManagerRpc::acceptAppFileChanges(qint64 appId)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_acceptAppFileChanges, { appId });
}

bool ConfAppManagerRpc::deleteApps(const QVector<qint64> &appIdList)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfAppManager_deleteApps, appIdListArgs(appIdList));
}

bool ConfAppManagerRpc::clearAlerts()
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_clearAlerts);
}

bool ConfAppManagerRpc::purgeApps()
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_purgeApps);
}

bool ConfAppManagerRpc::updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action)
{
    QVariantList args = appIdListArgs(appIdList);
    args << int(action);

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsBlocked, args);
}

bool ConfAppManagerRpc::updateAppsTimer(const QVector<qint64> &appIdList, int minutes)
{
    QVariantList args = appIdListArgs(appIdList);
    args << minutes;

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsTimer, args);
}

bool ConfAppManagerRpc::updateAppsGroup(
        const QVector<qint64> &appIdList, quint8 groupId, bool enabled)
{
    QVariantList args = appIdListArgs(appIdList);
    args << int(groupId) << enabled;

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsGroup, args);
}

bool ConfAppManagerRpc::addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId)
{
    QVariantList args = appIdListArgs(appIdList);
    args << int(ruleId);

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_addAppsRule, args);
}

bool ConfAppManagerRpc::updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId)
{
    QVariantList args = appIdListArgs(appIdList);
    args << int(proxyId);

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsProxy, args);
}

bool ConfAppManagerRpc::updateAppsBind(const QVector<qint64> &appIdList, quint8 bindId)
{
    QVariantList args = appIdListArgs(appIdList);
    args << int(bindId);

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsBind, args);
}

bool ConfAppManagerRpc::importAppsBackup(const QString &path)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_importAppsBackup, { path },
            /*resArgs=*/nullptr, ControlWorker::backupWaitMsecs);
}

bool ConfAppManagerRpc::updateDriverConf(bool onlyFlags)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateDriverConf, { onlyFlags });
}

QVariantList ConfAppManagerRpc::appToVarList(const App &app)
{
    QVariantList ruleSetList;
    VariantUtil::vectorToList(app.ruleSet, ruleSetList);

    return { app.isWildcard, app.applyParent, app.applyChild, app.applySpecChild, app.killChild,
        app.blockInbound, app.blockOutbound, app.blockInet, app.blockLan, app.parked, app.logStat,
        app.logAllowedConn, app.logBlockedConn, app.blocked, app.ask, app.killProcess,
        app.inLimitEnabled, app.outLimitEnabled, app.groups, app.speedLimits.in_limit_id,
        app.speedLimits.out_limit_id, app.proxyId, app.bindId, app.zones.accept_mask,
        app.zones.reject_mask, app.appId, app.appOriginPath, app.appPath, app.iconPath, app.appName,
        app.notes, app.scheduleAction, app.scheduleTime, app.filtersText, app.publisherId,
        app.trustPublisher, app.checkFileChanges, app.alertFilePath,
        fileSnapshotToVarList(app.fileSnapshot), ruleSetList };
}

App ConfAppManagerRpc::varListToApp(const QVariantList &v)
{
    App app;
    app.isWildcard = v.value(0).toBool();
    app.applyParent = v.value(1).toBool();
    app.applyChild = v.value(2).toBool();
    app.applySpecChild = v.value(3).toBool();
    app.killChild = v.value(4).toBool();
    app.blockInbound = v.value(5).toBool();
    app.blockOutbound = v.value(6).toBool();
    app.blockInet = v.value(7).toBool();
    app.blockLan = v.value(8).toBool();
    app.parked = v.value(9).toBool();
    app.logStat = v.value(10).toBool();
    app.logAllowedConn = v.value(11).toBool();
    app.logBlockedConn = v.value(12).toBool();
    app.blocked = v.value(13).toBool();
    app.ask = v.value(14).toBool();
    app.killProcess = v.value(15).toBool();
    app.inLimitEnabled = v.value(16).toBool();
    app.outLimitEnabled = v.value(17).toBool();
    app.groups = v.value(18).toUInt();
    app.speedLimits.in_limit_id = v.value(19).toUInt();
    app.speedLimits.out_limit_id = v.value(20).toUInt();
    app.proxyId = v.value(21).toUInt();
    app.bindId = v.value(22).toUInt();
    app.zones.accept_mask = v.value(23).toUInt();
    app.zones.reject_mask = v.value(24).toUInt();
    app.appId = v.value(25).toLongLong();
    app.appOriginPath = v.value(26).toString();
    app.appPath = v.value(27).toString();
    app.iconPath = v.value(28).toString();
    app.appName = v.value(29).toString();
    app.notes = v.value(30).toString();
    app.scheduleAction = v.value(31).toInt();
    app.scheduleTime = v.value(32).toDateTime();
    app.filtersText = v.value(33).toString();
    app.publisherId = v.value(34).toUInt();
    app.trustPublisher = v.value(35).toBool();
    app.checkFileChanges = v.value(36).toBool();
    app.alertFilePath = v.value(37).toString();
    app.fileSnapshot = varListToFileSnapshot(v.value(38).toList());
    VariantUtil::listToVector(v.value(39).toList(), app.ruleSet);
    return app;
}

bool ConfAppManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confAppManager = Fort::confAppManager();

    switch (p.command) {
    case Control::Rpc_ConfAppManager_appAlerted: {
        const bool alerted = p.args.value(0).toBool();

        emit confAppManager->appAlerted(alerted);
        return true;
    }
    case Control::Rpc_ConfAppManager_appsChanged: {
        emit confAppManager->appsChanged();
        return true;
    }
    case Control::Rpc_ConfAppManager_appUpdated: {
        emit confAppManager->appUpdated();
        return true;
    }
    case Control::Rpc_ConfAppManager_appDeleted: {
        const qint64 appId = p.args.value(0).toLongLong();
        const QString appPath = p.args.value(1).toString();

        emit confAppManager->appDeleted(appId, appPath);
        return true;
    }
    default: {
        r.ok = processConfAppManagerRpcResult(confAppManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfAppManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confAppManager = Fort::confAppManager();

    connect(confAppManager, &ConfAppManager::appAlerted, rpcManager, [=](bool alerted) {
        rpcManager->invokeOnClients(Control::Rpc_ConfAppManager_appAlerted, { alerted });
    });
    connect(confAppManager, &ConfAppManager::appsChanged, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfAppManager_appsChanged); });
    connect(confAppManager, &ConfAppManager::appUpdated, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfAppManager_appUpdated); });
    connect(confAppManager, &ConfAppManager::appDeleted, rpcManager,
            [=](qint64 appId, const QString &appPath) {
                rpcManager->invokeOnClients(
                        Control::Rpc_ConfAppManager_appDeleted, { appId, appPath });
            });
}
