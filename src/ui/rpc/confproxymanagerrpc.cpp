#include "confproxymanagerrpc.h"

#include <conf/proxy.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processConfProxyManager_addOrUpdateProxy(
        ConfProxyManager *confProxyManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Proxy proxy = ConfProxyManagerRpc::varListToProxy(p.args);

    const bool ok = confProxyManager->addOrUpdateProxy(proxy);
    r.args = { proxy.proxyId };
    return ok;
}

bool processConfProxyManager_deleteProxy(ConfProxyManager *confProxyManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confProxyManager->deleteProxy(p.args.value(0).toUInt());
}

bool processConfProxyManager_updateProxyName(ConfProxyManager *confProxyManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confProxyManager->updateProxyName(p.args.value(0).toUInt(), p.args.value(1).toString());
}

using processConfProxyManager_func = bool (*)(
        ConfProxyManager *confProxyManager, const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfProxyManager_func processConfProxyManager_funcList[] = {
    &processConfProxyManager_addOrUpdateProxy, // Rpc_ConfProxyManager_addOrUpdateProxy,
    &processConfProxyManager_deleteProxy, // Rpc_ConfProxyManager_deleteProxy,
    &processConfProxyManager_updateProxyName, // Rpc_ConfProxyManager_updateProxyName,
};

inline bool processConfProxyManagerRpcResult(
        ConfProxyManager *confProxyManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfProxyManager_func func = RpcManager::getProcessFunc(p.command,
            processConfProxyManager_funcList, Control::Rpc_ConfProxyManager_addOrUpdateProxy,
            Control::Rpc_ConfProxyManager_updateProxyName);

    return func ? func(confProxyManager, p, r) : false;
}

}

ConfProxyManagerRpc::ConfProxyManagerRpc(QObject *parent) : ConfProxyManager(parent)
{
    // Changed by the service
    connect(this, &ConfProxyManager::proxyAdded, this, &ConfProxyManagerRpc::resetProxyMasks);
    connect(this, &ConfProxyManager::proxyRemoved, this, &ConfProxyManagerRpc::resetProxyMasks);
    connect(this, &ConfProxyManager::proxyUpdated, this, &ConfProxyManagerRpc::resetProxyMasks);
}

bool ConfProxyManagerRpc::addOrUpdateProxy(Proxy &proxy)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(
                Control::Rpc_ConfProxyManager_addOrUpdateProxy, proxyToVarList(proxy), &resArgs))
        return false;

    proxy.proxyId = resArgs.value(0).toUInt();

    return true;
}

bool ConfProxyManagerRpc::deleteProxy(quint8 proxyId)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfProxyManager_deleteProxy, { proxyId });
}

bool ConfProxyManagerRpc::updateProxyName(quint8 proxyId, const QString &name)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfProxyManager_updateProxyName, { proxyId, name });
}

QVariantList ConfProxyManagerRpc::proxyToVarList(const Proxy &proxy)
{
    return { bool(proxy.proxyLocals), bool(proxy.filterLocalhost), bool(proxy.proxyIPv6),
        bool(proxy.proxyUdp), bool(proxy.proxyDns), proxy.type, proxy.proxyId, proxy.port,
        proxy.zones.accept_mask, proxy.zones.reject_mask, proxy.name, proxy.notes, proxy.host,
        proxy.userName, proxy.password };
}

Proxy ConfProxyManagerRpc::varListToProxy(const QVariantList &v)
{
    Proxy proxy;
    proxy.proxyLocals = v.value(0).toBool();
    proxy.filterLocalhost = v.value(1).toBool();
    proxy.proxyIPv6 = v.value(2).toBool();
    proxy.proxyUdp = v.value(3).toBool();
    proxy.proxyDns = v.value(4).toBool();
    proxy.type = ProxyType(v.value(5).toInt());
    proxy.proxyId = v.value(6).toUInt();
    proxy.port = v.value(7).toUInt();
    proxy.zones.accept_mask = v.value(8).toUInt();
    proxy.zones.reject_mask = v.value(9).toUInt();
    proxy.name = v.value(10).toString();
    proxy.notes = v.value(11).toString();
    proxy.host = v.value(12).toString();
    proxy.userName = v.value(13).toString();
    proxy.password = v.value(14).toString();
    return proxy;
}

bool ConfProxyManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confProxyManager = Fort::confProxyManager();

    switch (p.command) {
    case Control::Rpc_ConfProxyManager_proxyAdded: {
        emit confProxyManager->proxyAdded();
        return true;
    }
    case Control::Rpc_ConfProxyManager_proxyRemoved: {
        emit confProxyManager->proxyRemoved(p.args.value(0).toUInt(), p.args.value(1).toBool());
        return true;
    }
    case Control::Rpc_ConfProxyManager_proxyUpdated: {
        emit confProxyManager->proxyUpdated(p.args.value(0).toUInt());
        return true;
    }
    case Control::Rpc_ConfProxyManager_proxyRenamed: {
        emit confProxyManager->proxyRenamed();
        return true;
    }
    default: {
        r.ok = processConfProxyManagerRpcResult(confProxyManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfProxyManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confProxyManager = Fort::confProxyManager();

    connect(confProxyManager, &ConfProxyManager::proxyAdded, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfProxyManager_proxyAdded); });
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, rpcManager,
            [=](quint8 proxyId, bool defaultReset) {
                rpcManager->invokeOnClients(
                        Control::Rpc_ConfProxyManager_proxyRemoved, { proxyId, defaultReset });
            });
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, rpcManager, [=](quint8 proxyId) {
        rpcManager->invokeOnClients(Control::Rpc_ConfProxyManager_proxyUpdated, { proxyId });
    });
    connect(confProxyManager, &ConfProxyManager::proxyRenamed, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfProxyManager_proxyRenamed); });
}
