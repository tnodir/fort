#include "appinfomanagerrpc.h"

#include <sqlite/sqlitedb.h>

#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

AppInfoManagerRpc::AppInfoManagerRpc(const QString &filePath, bool noCache, QObject *parent) :
    AppInfoManager(filePath, parent,
            (noCache ? SqliteDb::OpenDefaultReadWrite : SqliteDb::OpenDefaultReadOnly))
{
}

void AppInfoManagerRpc::setUp()
{
    AppInfoManager::setUp();

    // The service's answers won't come
    auto rpcManager = Fort::dependency<RpcManager>();

    connect(rpcManager->client(), &ControlWorker::disconnected, this,
            &AppInfoManager::contentHashLookupsLost);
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

bool AppInfoManagerRpc::lookupContentHash(const QString &appPath, QString *errorText)
{
    if (rpcManager()->callOnServer(Control::Rpc_AppInfoManager_lookupContentHash, { appPath }))
        return true;

    // The service's refusal has no message
    if (errorText) {
        *errorText = rpcManager()->errorMessage();
    }

    return false;
}

bool AppInfoManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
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
    case Control::Rpc_AppInfoManager_lookupContentHash: {
        r.ok = appInfoManager->lookupContentHash(p.args.value(0).toString());
        r.isSendResult = true;
        return true;
    }
    case Control::Rpc_AppInfoManager_lookupContentHashFinished: {
        // The master's own notification
        if (Fort::settings()->isMaster())
            return false;

        emit appInfoManager->lookupContentHashFinished(
                p.args.value(0).toString(), p.args.value(1).toByteArray());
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
    connect(appInfoManager, &AppInfoManager::lookupContentHashFinished, rpcManager,
            [=](const QString &appPath, const QByteArray &contentHash) {
                rpcManager->invokeOnClients(Control::Rpc_AppInfoManager_lookupContentHashFinished,
                        { appPath, contentHash });
            });
}

void AppInfoManagerRpc::setupClientSignals(RpcManager *rpcManager)
{
    connect(rpcManager->client(), &ControlWorker::connected, Fort::appInfoManager(),
            &AppInfoManager::lookupsLost);
}
