#include "proxymanagerrpc.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

QVariantList proxyStatesToVarList(const QList<ProxyRelayProxyState> &proxyStates)
{
    QVariantList list;

    for (const ProxyRelayProxyState &state : proxyStates) {
        list.append(QVariant(QVariantList {
                state.failed,
                state.udpRefused,
                state.proxyId,
                state.tunnelsCount,
                state.udpAssocsCount,
                state.errorTime,
                state.errorMessage,
        }));
    }

    return list;
}

QList<ProxyRelayProxyState> proxyStatesFromVarList(const QVariantList &list)
{
    QList<ProxyRelayProxyState> proxyStates;

    for (const QVariant &v : list) {
        const QVariantList vars = v.toList();

        proxyStates.append({
                .failed = vars.value(0).toBool(),
                .udpRefused = vars.value(1).toBool(),
                .proxyId = quint8(vars.value(2).toUInt()),
                .tunnelsCount = quint16(vars.value(3).toUInt()),
                .udpAssocsCount = quint16(vars.value(4).toUInt()),
                .errorTime = vars.value(5).toLongLong(),
                .errorMessage = vars.value(6).toString(),
        });
    }

    return proxyStates;
}

bool processProxyManager_updateState(const ProcessCommandArgs &p)
{
    if (auto proxyManager = qobject_cast<ProxyManagerRpc *>(Fort::proxyManager())) {
        ProxyRelayStatus status = {
            .unresolvedMask = p.args.value(0).toUInt(),
            .errorMessage = p.args.value(2).toString(),
            .proxyStates = proxyStatesFromVarList(p.args.value(3).toList()),
        };
        status.relayPorts.v = p.args.value(1).toULongLong();

        proxyManager->updateState(status);
    }
    return true;
}

}

ProxyManagerRpc::ProxyManagerRpc(QObject *parent) : ProxyManager(parent) { }

QVariantList ProxyManagerRpc::updateState_args()
{
    const ProxyRelayStatus &status = Fort::proxyManager()->status();

    return { status.unresolvedMask, qulonglong(status.relayPorts.v), status.errorMessage,
        proxyStatesToVarList(status.proxyStates) };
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
