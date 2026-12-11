#include "proxymanagerrpc.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processProxyManager_updateState(const ProcessCommandArgs &p)
{
    if (auto proxyManager = qobject_cast<ProxyManagerRpc *>(Fort::proxyManager())) {
        ProxyRelayStatus status = {
            .running = p.args.value(0).toBool(),
            .unresolvedMask = p.args.value(1).toUInt(),
            .errorMessage = p.args.value(3).toString(),
        };
        status.relayPorts.v = p.args.value(2).toULongLong();

        proxyManager->updateState(status);
    }
    return true;
}

}

ProxyManagerRpc::ProxyManagerRpc(QObject *parent) : ProxyManager(parent) { }

QVariantList ProxyManagerRpc::updateState_args()
{
    const ProxyRelayStatus &status = Fort::proxyManager()->status();

    return { status.running, status.unresolvedMask, qulonglong(status.relayPorts.v),
        status.errorMessage };
}

bool ProxyManagerRpc::processInitClient(ControlWorker *w)
{
    if (!Fort::proxyManager())
        return true; // on Windows 7

    return w->sendCommand(Control::Rpc_ProxyManager_updateState, updateState_args());
}

bool ProxyManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    switch (p.command) {
    case Control::Rpc_ProxyManager_updateState: {
        return processProxyManager_updateState(p);
    }
    default:
        return false;
    }
}

void ProxyManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto proxyManager = Fort::proxyManager();
    if (!proxyManager)
        return; // on Windows 7

    connect(proxyManager, &ProxyManager::statusChanged, rpcManager, [=] {
        rpcManager->invokeOnClients(
                Control::Rpc_ProxyManager_updateState, ProxyManagerRpc::updateState_args());
    });
}
