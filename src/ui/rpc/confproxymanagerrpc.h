#ifndef CONFPROXYMANAGERRPC_H
#define CONFPROXYMANAGERRPC_H

#include <conf/confproxymanager.h>
#include <control/control_types.h>

class RpcManager;

class ConfProxyManagerRpc : public ConfProxyManager
{
    Q_OBJECT

public:
    explicit ConfProxyManagerRpc(QObject *parent = nullptr);

    bool addOrUpdateProxy(Proxy &proxy) override;
    bool deleteProxy(quint8 proxyId) override;
    bool updateProxyName(quint8 proxyId, const QString &name) override;

    static QVariantList proxyToVarList(const Proxy &proxy);
    static Proxy varListToProxy(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
};

#endif // CONFPROXYMANAGERRPC_H
