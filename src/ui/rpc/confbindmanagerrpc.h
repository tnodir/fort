#ifndef CONFBINDMANAGERRPC_H
#define CONFBINDMANAGERRPC_H

#include <conf/confbindmanager.h>
#include <control/control_types.h>

class RpcManager;

class ConfBindManagerRpc : public ConfBindManager
{
    Q_OBJECT

public:
    explicit ConfBindManagerRpc(QObject *parent = nullptr);

    bool addOrUpdateBind(Bind &bind) override;
    bool deleteBind(quint8 bindId) override;

    static QVariantList bindToVarList(const Bind &bind);
    static Bind varListToBind(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
};

#endif // CONFBINDMANAGERRPC_H
