#ifndef REPORTMANAGERRPC_H
#define REPORTMANAGERRPC_H

#include <control/control_types.h>
#include <report/reportmanager.h>

class RpcManager;

class ReportManagerRpc : public ReportManager
{
    Q_OBJECT

public:
    explicit ReportManagerRpc(QObject *parent = nullptr);

    void setUp() override;

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);

public slots:
    int createReport() override;
    void removeReport(int reportId) override;
};

#endif // REPORTMANAGERRPC_H
