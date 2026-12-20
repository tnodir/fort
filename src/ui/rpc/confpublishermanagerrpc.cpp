#include "confpublishermanagerrpc.h"

#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processConfPublisherManager_addPublisher(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Publisher publisher = ConfPublisherManagerRpc::varListToPublisher(p.args);

    const bool ok = confPublisherManager->addPublisher(publisher);
    r.args = { publisher.publisherId, publisher.roots };
    return ok;
}

bool processConfPublisherManager_updatePublisherRoots(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confPublisherManager->updatePublisherRoots(
            ConfPublisherManagerRpc::varListToPublisher(p.args));
}

bool processConfPublisherManager_deletePublisher(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confPublisherManager->deletePublisher(p.args.value(0).toUInt());
}

bool processConfPublisherManager_addTrustedPublisher(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    Publisher publisher = ConfPublisherManagerRpc::varListToPublisher(p.args);

    const bool ok = confPublisherManager->addTrustedPublisher(publisher);
    r.args = { publisher.publisherId, publisher.roots };
    return ok;
}

bool processConfPublisherManager_updateTrustedPublisherEnabled(
        ConfPublisherManager *confPublisherManager, const ProcessCommandArgs &p,
        ProcessCommandResult & /*r*/)
{
    return confPublisherManager->updateTrustedPublisherEnabled(
            p.args.value(0).toUInt(), p.args.value(1).toBool());
}

bool processConfPublisherManager_deleteTrustedPublisher(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confPublisherManager->deleteTrustedPublisher(p.args.value(0).toUInt());
}

using processConfPublisherManager_func = bool (*)(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfPublisherManager_func processConfPublisherManager_funcList[] = {
    &processConfPublisherManager_addPublisher, // Rpc_ConfPublisherManager_addPublisher,
    &processConfPublisherManager_updatePublisherRoots, // Rpc_ConfPublisherManager_updatePublisherRoots,
    &processConfPublisherManager_deletePublisher, // Rpc_ConfPublisherManager_deletePublisher,
    &processConfPublisherManager_addTrustedPublisher, // Rpc_ConfPublisherManager_addTrustedPublisher,
    &processConfPublisherManager_updateTrustedPublisherEnabled, // Rpc_ConfPublisherManager_updateTrustedPublisherEnabled,
    &processConfPublisherManager_deleteTrustedPublisher, // Rpc_ConfPublisherManager_deleteTrustedPublisher,
};

inline bool processConfPublisherManagerRpcResult(ConfPublisherManager *confPublisherManager,
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfPublisherManager_func func = RpcManager::getProcessFunc(p.command,
            processConfPublisherManager_funcList, Control::Rpc_ConfPublisherManager_addPublisher,
            Control::Rpc_ConfPublisherManager_deleteTrustedPublisher);

    return func ? func(confPublisherManager, p, r) : false;
}

}

ConfPublisherManagerRpc::ConfPublisherManagerRpc(QObject *parent) : ConfPublisherManager(parent) { }

bool ConfPublisherManagerRpc::addPublisher(Publisher &publisher)
{
    return addPublisherOnServer(Control::Rpc_ConfPublisherManager_addPublisher, publisher);
}

bool ConfPublisherManagerRpc::updatePublisherRoots(const Publisher &publisher)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfPublisherManager_updatePublisherRoots, publisherToVarList(publisher));
}

bool ConfPublisherManagerRpc::deletePublisher(quint16 publisherId)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfPublisherManager_deletePublisher, { publisherId });
}

bool ConfPublisherManagerRpc::addTrustedPublisher(Publisher &publisher)
{
    return addPublisherOnServer(Control::Rpc_ConfPublisherManager_addTrustedPublisher, publisher);
}

bool ConfPublisherManagerRpc::updateTrustedPublisherEnabled(quint16 publisherId, bool enabled)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfPublisherManager_updateTrustedPublisherEnabled,
            { publisherId, enabled });
}

bool ConfPublisherManagerRpc::deleteTrustedPublisher(quint16 publisherId)
{
    return rpcManager()->doOnServer(
            Control::Rpc_ConfPublisherManager_deleteTrustedPublisher, { publisherId });
}

QVariantList ConfPublisherManagerRpc::publisherToVarList(const Publisher &publisher)
{
    return { publisher.publisherId, publisher.signer, publisher.name, publisher.subject,
        publisher.roots };
}

Publisher ConfPublisherManagerRpc::varListToPublisher(const QVariantList &v)
{
    Publisher publisher;
    publisher.publisherId = v.value(0).toUInt();
    publisher.signer = v.value(1).toString();
    publisher.name = v.value(2).toString();
    publisher.subject = v.value(3).toString();
    publisher.roots = v.value(4).toStringList();
    return publisher;
}

bool ConfPublisherManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confPublisherManager = Fort::confPublisherManager();

    switch (p.command) {
    case Control::Rpc_ConfPublisherManager_publishersChanged: {
        confPublisherManager->clearCache();

        emit confPublisherManager->publishersChanged();
        return true;
    }
    default: {
        r.ok = processConfPublisherManagerRpcResult(confPublisherManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfPublisherManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confPublisherManager = Fort::confPublisherManager();

    connect(confPublisherManager, &ConfPublisherManager::publishersChanged, rpcManager, [=] {
        rpcManager->invokeOnClients(Control::Rpc_ConfPublisherManager_publishersChanged);
    });
}

bool ConfPublisherManagerRpc::addPublisherOnServer(Control::Command cmd, Publisher &publisher)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(cmd, publisherToVarList(publisher), &resArgs))
        return false;

    publisher.publisherId = resArgs.value(0).toUInt();
    publisher.roots = resArgs.value(1).toStringList();

    return true;
}
