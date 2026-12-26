#include "confbindmanagerrpc.h"

#include <conf/bind.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processConfBindManager_addOrUpdateBind(
        ConfBindManager *confBindManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Bind bind = ConfBindManagerRpc::varListToBind(p.args);

    const bool ok = confBindManager->addOrUpdateBind(bind);
    r.args = { bind.bindId };
    return ok;
}

bool processConfBindManager_deleteBind(
        ConfBindManager *confBindManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confBindManager->deleteBind(p.args.value(0).toUInt());
}

using processConfBindManager_func = bool (*)(
        ConfBindManager *confBindManager, const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfBindManager_func processConfBindManager_funcList[] = {
    &processConfBindManager_addOrUpdateBind, // Rpc_ConfBindManager_addOrUpdateBind,
    &processConfBindManager_deleteBind, // Rpc_ConfBindManager_deleteBind,
};

inline bool processConfBindManagerRpcResult(
        ConfBindManager *confBindManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfBindManager_func func = RpcManager::getProcessFunc(p.command,
            processConfBindManager_funcList, Control::Rpc_ConfBindManager_addOrUpdateBind,
            Control::Rpc_ConfBindManager_deleteBind);

    return func ? func(confBindManager, p, r) : false;
}

}

ConfBindManagerRpc::ConfBindManagerRpc(QObject *parent) : ConfBindManager(parent)
{
    // Changed by the service
    connect(this, &ConfBindManager::bindAdded, this, &ConfBindManagerRpc::resetDriverBinds);
    connect(this, &ConfBindManager::bindRemoved, this, &ConfBindManagerRpc::resetDriverBinds);
    connect(this, &ConfBindManager::bindUpdated, this, &ConfBindManagerRpc::resetDriverBinds);
}

bool ConfBindManagerRpc::addOrUpdateBind(Bind &bind)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(
                Control::Rpc_ConfBindManager_addOrUpdateBind, bindToVarList(bind), &resArgs))
        return false;

    bind.bindId = resArgs.value(0).toUInt();

    return true;
}

bool ConfBindManagerRpc::deleteBind(quint8 bindId)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfBindManager_deleteBind, { bindId });
}

QVariantList ConfBindManagerRpc::bindToVarList(const Bind &bind)
{
    return { bind.bindUdp, bind.bindId, bind.name, bind.adapterGuid };
}

Bind ConfBindManagerRpc::varListToBind(const QVariantList &v)
{
    Bind bind;
    bind.bindUdp = v.value(0).toBool();
    bind.bindId = v.value(1).toUInt();
    bind.name = v.value(2).toString();
    bind.adapterGuid = v.value(3).toString();
    return bind;
}

bool ConfBindManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confBindManager = Fort::confBindManager();

    switch (p.command) {
    case Control::Rpc_ConfBindManager_bindAdded: {
        emit confBindManager->bindAdded();
        return true;
    }
    case Control::Rpc_ConfBindManager_bindRemoved: {
        emit confBindManager->bindRemoved(p.args.value(0).toUInt());
        return true;
    }
    case Control::Rpc_ConfBindManager_bindUpdated: {
        emit confBindManager->bindUpdated(p.args.value(0).toUInt());
        return true;
    }
    default: {
        r.ok = processConfBindManagerRpcResult(confBindManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfBindManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confBindManager = Fort::confBindManager();

    connect(confBindManager, &ConfBindManager::bindAdded, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfBindManager_bindAdded); });
    connect(confBindManager, &ConfBindManager::bindRemoved, rpcManager, [=](quint8 bindId) {
        rpcManager->invokeOnClients(Control::Rpc_ConfBindManager_bindRemoved, { bindId });
    });
    connect(confBindManager, &ConfBindManager::bindUpdated, rpcManager, [=](quint8 bindId) {
        rpcManager->invokeOnClients(Control::Rpc_ConfBindManager_bindUpdated, { bindId });
    });
}
