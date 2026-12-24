#ifndef CONNTRAFMANAGERRPC_H
#define CONNTRAFMANAGERRPC_H

#include <control/control_types.h>
#include <stat/conntrafmanager.h>

class RpcManager;

class ConnTrafManagerRpc : public ConnTrafManager
{
    Q_OBJECT

public:
    explicit ConnTrafManagerRpc(const QString &filePath, QObject *parent = nullptr);

    void setUp() override;

    bool clearHistory() override;
    bool clearAppHistory(const QString &appPath) override;

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);

private:
    void openCreatedDb();
};

#endif // CONNTRAFMANAGERRPC_H
