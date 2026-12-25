#include "autoupdatemanagerrpc.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>
#include <util/ioc/ioccontainer.h>

using namespace Fort;

namespace {

inline bool processAutoUpdateManager_updateState(
        AutoUpdateManager *autoUpdateManager, const ProcessCommandArgs &p)
{
    if (auto aum = qobject_cast<AutoUpdateManagerRpc *>(autoUpdateManager)) {
        aum->updateState(p.args);
    }
    return true;
}

inline bool processAutoUpdateManager_restartClients(
        AutoUpdateManager *autoUpdateManager, const ProcessCommandArgs &p)
{
    const bool restarting = p.args.value(0).toBool();

    if (qobject_cast<AutoUpdateManagerRpc *>(autoUpdateManager)) {
        autoUpdateManager->onRestartClient(restarting);
    } else {
        emit autoUpdateManager->restartClients(restarting);
    }
    return true;
}

bool processAutoUpdateManager_startDownload(AutoUpdateManager *autoUpdateManager,
        const ProcessCommandArgs & /*p*/, ProcessCommandResult & /*r*/)
{
    return autoUpdateManager->startDownload();
}

bool processAutoUpdateManager_runInstaller(AutoUpdateManager *autoUpdateManager,
        const ProcessCommandArgs & /*p*/, ProcessCommandResult & /*r*/)
{
    return autoUpdateManager->runInstaller(/*silent=*/true);
}

using processAutoUpdateManager_func = bool (*)(
        AutoUpdateManager *autoUpdateManager, const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processAutoUpdateManager_func processAutoUpdateManager_funcList[] = {
    &processAutoUpdateManager_startDownload, // Rpc_AutoUpdateManager_startDownload,
    &processAutoUpdateManager_runInstaller, // Rpc_AutoUpdateManager_runInstaller,
};

inline bool processAutoUpdateManagerRpcResult(
        AutoUpdateManager *autoUpdateManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processAutoUpdateManager_func func = RpcManager::getProcessFunc(p.command,
            processAutoUpdateManager_funcList, Control::Rpc_AutoUpdateManager_startDownload,
            Control::Rpc_AutoUpdateManager_runInstaller);

    return func ? func(autoUpdateManager, p, r) : false;
}

}

AutoUpdateManagerRpc::AutoUpdateManagerRpc(const QString &updatePath, QObject *parent) :
    AutoUpdateManager(updatePath, parent)
{
}

void AutoUpdateManagerRpc::setBytesReceived(int v)
{
    if (m_bytesReceived != v) {
        m_bytesReceived = v;
        emit bytesReceivedChanged(v);
    }
}

void AutoUpdateManagerRpc::updateState(const QVariantList &args)
{
    setBytesReceived(args.value(1).toInt());
    setFileName(args.value(2).toString());
    setDownloadChecksum(args.value(3).toString());
    setErrorText(args.value(4).toString());

    // The last: the window shows the other values on the flags' change
    setFlags(Flags(args.value(0).toInt()));
}

QVariantList AutoUpdateManagerRpc::updateState_args()
{
    auto autoUpdateManager = Fort::autoUpdateManager();

    const auto flags = autoUpdateManager->flags();
    const auto bytesReceived = autoUpdateManager->bytesReceived();
    const auto fileName = autoUpdateManager->fileName();
    const auto downloadChecksum = autoUpdateManager->downloadChecksum();
    const auto errorText = autoUpdateManager->errorText();

    return { int(flags), bytesReceived, fileName, downloadChecksum, errorText };
}

bool AutoUpdateManagerRpc::processInitClient(ControlWorker *w)
{
    return w->sendCommand(Control::Rpc_AutoUpdateManager_updateState, updateState_args());
}

bool AutoUpdateManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto autoUpdateManager = Fort::autoUpdateManager();

    switch (p.command) {
    case Control::Rpc_AutoUpdateManager_updateState: {
        return processAutoUpdateManager_updateState(autoUpdateManager, p);
    }
    case Control::Rpc_AutoUpdateManager_restartClients: {
        return processAutoUpdateManager_restartClients(autoUpdateManager, p);
    }
    default: {
        r.ok = processAutoUpdateManagerRpcResult(autoUpdateManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void AutoUpdateManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto autoUpdateManager = Fort::autoUpdateManager();

    const auto updateClientStates = [=] {
        rpcManager->invokeOnClients(Control::Rpc_AutoUpdateManager_updateState,
                AutoUpdateManagerRpc::updateState_args());
    };

    connect(autoUpdateManager, &AutoUpdateManager::flagsChanged, rpcManager, updateClientStates);
    connect(autoUpdateManager, &AutoUpdateManager::bytesReceivedChanged, rpcManager,
            updateClientStates);
    connect(autoUpdateManager, &AutoUpdateManager::errorTextChanged, rpcManager,
            updateClientStates);

    connect(autoUpdateManager, &AutoUpdateManager::restartClients, rpcManager,
            [=](bool restarting) {
                rpcManager->invokeOnClients(
                        Control::Rpc_AutoUpdateManager_restartClients, { restarting });
            });
}

bool AutoUpdateManagerRpc::startDownload()
{
    return rpcManager()->doOnServer(Control::Rpc_AutoUpdateManager_startDownload);
}

bool AutoUpdateManagerRpc::runInstaller(bool silent)
{
    // The Installer's wizard runs in the user's session
    if (!silent) {
        return AutoUpdateManager::runInstaller(/*silent=*/false);
    }

    return rpcManager()->doOnServer(Control::Rpc_AutoUpdateManager_runInstaller);
}

void AutoUpdateManagerRpc::setupManager()
{
    setupConfManager();
    setupClientSignals();
}

void AutoUpdateManagerRpc::setupClientSignals()
{
    connect(this, &AutoUpdateManager::restartClients, rpcManager(), [=](bool restarting) {
        rpcManager()->invokeOnServer(Control::Rpc_AutoUpdateManager_restartClients, { restarting });
    });
}
