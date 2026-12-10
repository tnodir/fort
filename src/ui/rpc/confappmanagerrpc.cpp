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

bool processConfAppManager_addPublisher(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Publisher publisher = ConfAppManagerRpc::varListToPublisher(p.args);

    const bool ok = confAppManager->addPublisher(publisher);
    r.args = { publisher.publisherId };
    return ok;
}

bool processConfAppManager_deletePublisher(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confAppManager->deletePublisher(p.args.value(0).toUInt());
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
    QVector<qint64> appIdList;
    VariantUtil::listToVector(p.args.value(0).toList(), appIdList);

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
    QVector<qint64> appIdList;
    VariantUtil::listToVector(p.args.value(0).toList(), appIdList);

    return confAppManager->updateAppsBlocked(appIdList, App::Action(p.args.value(1).toInt()));
}

bool processConfAppManager_updateAppsTimer(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    QVector<qint64> appIdList;
    VariantUtil::listToVector(p.args.value(0).toList(), appIdList);

    return confAppManager->updateAppsTimer(appIdList, p.args.value(1).toInt());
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
    &processConfAppManager_addPublisher, // Rpc_ConfAppManager_addPublisher,
    &processConfAppManager_deletePublisher, // Rpc_ConfAppManager_deletePublisher,
    &processConfAppManager_addOrUpdateAppPath, // Rpc_ConfAppManager_addOrUpdateAppPath,
    &processConfAppManager_addOrUpdateApp, // Rpc_ConfAppManager_addOrUpdateApp,
    &processConfAppManager_updateAppName, // Rpc_ConfAppManager_updateAppName,
    &processConfAppManager_acceptAppFileChanges, // Rpc_ConfAppManager_acceptAppFileChanges,
    &processConfAppManager_deleteApps, // Rpc_ConfAppManager_deleteApps,
    &processConfAppManager_clearAlerts, // Rpc_ConfAppManager_clearAlerts,
    &processConfAppManager_purgeApps, // Rpc_ConfAppManager_purgeApps,
    &processConfAppManager_updateAppsBlocked, // Rpc_ConfAppManager_updateAppsBlocked,
    &processConfAppManager_updateAppsTimer, // Rpc_ConfAppManager_updateAppsTimer,
    &processConfAppManager_importAppsBackup, // Rpc_ConfAppManager_importAppsBackup,
    &processConfAppManager_updateDriverConf, // Rpc_ConfAppManager_updateDriverConf,
};

inline bool processConfAppManagerRpcResult(
        ConfAppManager *confAppManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfAppManager_func func = RpcManager::getProcessFunc(p.command,
            processConfAppManager_funcList, Control::Rpc_ConfAppManager_addPublisher,
            Control::Rpc_ConfAppManager_updateDriverConf);

    return func ? func(confAppManager, p, r) : false;
}

}

ConfAppManagerRpc::ConfAppManagerRpc(QObject *parent) : ConfAppManager(parent) { }

bool ConfAppManagerRpc::addPublisher(Publisher &publisher)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(
                Control::Rpc_ConfAppManager_addPublisher, publisherToVarList(publisher), &resArgs))
        return false;

    publisher.publisherId = resArgs.value(0).toUInt();

    return true;
}

bool ConfAppManagerRpc::deletePublisher(quint16 publisherId)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_deletePublisher, { publisherId });
}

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
    QVariantList appIdVarList;
    VariantUtil::vectorToList(appIdList, appIdVarList);

    QVariantList args;
    VariantUtil::addToList(args, QVariant(appIdVarList));

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_deleteApps, args);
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
    QVariantList appIdVarList;
    VariantUtil::vectorToList(appIdList, appIdVarList);

    QVariantList args;
    VariantUtil::addToList(args, QVariant(appIdVarList));
    args << int(action);

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsBlocked, args);
}

bool ConfAppManagerRpc::updateAppsTimer(const QVector<qint64> &appIdList, int minutes)
{
    QVariantList appIdVarList;
    VariantUtil::vectorToList(appIdList, appIdVarList);

    QVariantList args;
    VariantUtil::addToList(args, QVariant(appIdVarList));
    args << minutes;

    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateAppsTimer, args);
}

bool ConfAppManagerRpc::importAppsBackup(const QString &path)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_importAppsBackup, { path });
}

bool ConfAppManagerRpc::updateDriverConf(bool onlyFlags)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfAppManager_updateDriverConf, { onlyFlags });
}

QVariantList ConfAppManagerRpc::publisherToVarList(const Publisher &publisher)
{
    return { publisher.publisherId, publisher.signer, publisher.name, publisher.subject };
}

Publisher ConfAppManagerRpc::varListToPublisher(const QVariantList &v)
{
    Publisher publisher;
    publisher.publisherId = v.value(0).toUInt();
    publisher.signer = v.value(1).toString();
    publisher.name = v.value(2).toString();
    publisher.subject = v.value(3).toString();
    return publisher;
}

QVariantList ConfAppManagerRpc::appToVarList(const App &app)
{
    QVariantList ruleSetList;
    VariantUtil::vectorToList(app.ruleSet, ruleSetList);

    return { app.isWildcard, app.applyParent, app.applyChild, app.applySpecChild, app.killChild,
        app.blockInbound, app.blockOutbound, app.lanOnly, app.parked, app.logStat,
        app.logAllowedConn, app.logBlockedConn, app.blocked, app.ask, app.killProcess,
        app.inLimitEnabled, app.outLimitEnabled, app.groups, app.speedLimits.in_limit_id,
        app.speedLimits.out_limit_id, app.proxyId, app.zones.accept_mask, app.zones.reject_mask,
        app.appId, app.appOriginPath, app.appPath, app.iconPath, app.appName, app.notes,
        app.scheduleAction, app.scheduleTime, app.filtersText, app.publisherId,
        app.checkFileChanges, app.fileSnapshot.version, app.fileSnapshot.signer,
        app.fileSnapshot.subject, app.fileSnapshot.signStatus, app.fileSnapshot.hash,
        app.fileSnapshot.acceptTime, app.fileSnapshot.prevVersion, app.fileSnapshot.prevHash,
        app.fileSnapshot.updateTime, ruleSetList };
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
    app.lanOnly = v.value(7).toBool();
    app.parked = v.value(8).toBool();
    app.logStat = v.value(9).toBool();
    app.logAllowedConn = v.value(10).toBool();
    app.logBlockedConn = v.value(11).toBool();
    app.blocked = v.value(12).toBool();
    app.ask = v.value(13).toBool();
    app.killProcess = v.value(14).toBool();
    app.inLimitEnabled = v.value(15).toBool();
    app.outLimitEnabled = v.value(16).toBool();
    app.groups = v.value(17).toUInt();
    app.speedLimits.in_limit_id = v.value(18).toUInt();
    app.speedLimits.out_limit_id = v.value(19).toUInt();
    app.proxyId = v.value(20).toUInt();
    app.zones.accept_mask = v.value(21).toUInt();
    app.zones.reject_mask = v.value(22).toUInt();
    app.appId = v.value(23).toLongLong();
    app.appOriginPath = v.value(24).toString();
    app.appPath = v.value(25).toString();
    app.iconPath = v.value(26).toString();
    app.appName = v.value(27).toString();
    app.notes = v.value(28).toString();
    app.scheduleAction = v.value(29).toInt();
    app.scheduleTime = v.value(30).toDateTime();
    app.filtersText = v.value(31).toString();
    app.publisherId = v.value(32).toUInt();
    app.checkFileChanges = v.value(33).toBool();
    app.fileSnapshot.version = v.value(34).toString();
    app.fileSnapshot.signer = v.value(35).toString();
    app.fileSnapshot.subject = v.value(36).toString();
    app.fileSnapshot.signStatus = v.value(37).toInt();
    app.fileSnapshot.hash = v.value(38).toByteArray();
    app.fileSnapshot.acceptTime = v.value(39).toDateTime();
    app.fileSnapshot.prevVersion = v.value(40).toString();
    app.fileSnapshot.prevHash = v.value(41).toByteArray();
    app.fileSnapshot.updateTime = v.value(42).toDateTime();
    VariantUtil::listToVector(v.value(43).toList(), app.ruleSet);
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

        emit confAppManager->appDeleted(appId);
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
    connect(confAppManager, &ConfAppManager::appDeleted, rpcManager, [=](qint64 appId) {
        rpcManager->invokeOnClients(Control::Rpc_ConfAppManager_appDeleted, { appId });
    });
}
