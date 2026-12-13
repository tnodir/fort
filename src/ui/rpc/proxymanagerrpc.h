#ifndef PROXYMANAGERRPC_H
#define PROXYMANAGERRPC_H

#include <control/control_types.h>
#include <proxy/proxymanager.h>

class ControlWorker;
class RpcManager;

class ProxyManagerRpc : public ProxyManager
{
    Q_OBJECT

public:
    explicit ProxyManagerRpc(QObject *parent = nullptr);

    void setUp() override { }
    void tearDown() override { }

    void updateState(const ProxyRelayStatus &status) { setStatus(status); }

    static QVariantList updateState_args();

    static bool processInitClient(ControlWorker *w);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
};

#endif // PROXYMANAGERRPC_H
