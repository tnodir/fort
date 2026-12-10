#include "appinfomanagerrpc.h"

#include <sqlite/sqlitedb.h>

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

AppInfoManagerRpc::AppInfoManagerRpc(const QString &filePath, bool noCache, QObject *parent) :
    AppInfoManager(filePath, parent,
            (noCache ? SqliteDb::OpenDefaultReadWrite : SqliteDb::OpenDefaultReadOnly))
{
}

bool AppInfoManagerRpc::lookupAppInfo(const QString &appPath, bool withSign)
{
    if (withSign && isSignLookupRefused())
        return false;

    const bool ok = rpcManager()->invokeOnServer(
            Control::Rpc_AppInfoManager_lookupAppInfo, { appPath, withSign });

    if (withSign) {
        m_isSignLookupFailed = !ok;
    }

    return ok;
}

// The failed lookup is repeated on every cacheChanged: its error is shown once, till the Service is
// connected again
bool AppInfoManagerRpc::isSignLookupRefused() const
{
    return m_isSignLookupFailed && !rpcManager()->client()->isConnected();
}

bool AppInfoManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    auto appInfoManager = Fort::appInfoManager();

    switch (p.command) {
    case Control::Rpc_AppInfoManager_lookupAppInfo: {
        appInfoManager->lookupAppInfo(p.args.value(0).toString(), p.args.value(1).toBool());
        return true;
    }
    case Control::Rpc_AppInfoManager_checkLookupInfoFinished: {
        appInfoManager->checkLookupInfoFinished(
                p.args.value(0).toString(), p.args.value(1).toBool());
        return true;
    }
    default:
        return false;
    }
}

void AppInfoManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto appInfoManager = Fort::appInfoManager();

    connect(appInfoManager, &AppInfoManager::lookupInfoFinished, rpcManager,
            [=](const QString &appPath, const AppInfo & /*appInfo*/, bool withSign) {
                rpcManager->invokeOnClients(
                        Control::Rpc_AppInfoManager_checkLookupInfoFinished, { appPath, withSign });
            });
}

void AppInfoManagerRpc::setupClientSignals(RpcManager *rpcManager)
{
    connect(rpcManager->client(), &ControlWorker::connected, Fort::appInfoManager(),
            &AppInfoManager::lookupsLost);
}
