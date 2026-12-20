#ifndef CONFPUBLISHERMANAGERRPC_H
#define CONFPUBLISHERMANAGERRPC_H

#include <conf/confpublishermanager.h>
#include <control/control_types.h>

class RpcManager;

class ConfPublisherManagerRpc : public ConfPublisherManager
{
    Q_OBJECT

public:
    explicit ConfPublisherManagerRpc(QObject *parent = nullptr);

    bool addPublisher(Publisher &publisher) override;
    bool updatePublisherRoots(const Publisher &publisher) override;
    bool deletePublisher(quint16 publisherId) override;

    bool addTrustedPublisher(Publisher &publisher) override;
    bool updateTrustedPublisherEnabled(quint16 publisherId, bool enabled) override;
    bool deleteTrustedPublisher(quint16 publisherId) override;

    static QVariantList publisherToVarList(const Publisher &publisher);
    static Publisher varListToPublisher(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);

protected:
    void setupKnownPublishers() override { }

private:
    bool addPublisherOnServer(Control::Command cmd, Publisher &publisher);
};

#endif // CONFPUBLISHERMANAGERRPC_H
