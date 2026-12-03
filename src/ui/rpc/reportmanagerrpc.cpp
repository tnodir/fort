#include "reportmanagerrpc.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

ReportManagerRpc::ReportManagerRpc(QObject *parent) : ReportManager(parent) { }

void ReportManagerRpc::setUp()
{
    // The service's report won't come
    auto rpcManager = Fort::dependency<RpcManager>();

    connect(rpcManager->client(), &ControlWorker::disconnected, this,
            &ReportManagerRpc::resetSaving);
}

int ReportManagerRpc::createReport()
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(Control::Rpc_ReportManager_createReport, {}, &resArgs))
        return ReportFailed;

    return resArgs.value(0, int(ReportFailed)).toInt();
}

void ReportManagerRpc::removeReport(int reportId)
{
    rpcManager()->invokeOnServer(Control::Rpc_ReportManager_removeReport, { reportId });
}

bool ReportManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto reportManager = Fort::reportManager();

    switch (p.command) {
    case Control::Rpc_ReportManager_createReport: {
        r.ok = true;
        r.args = { reportManager->createReport() };
        r.isSendResult = true;
        return true;
    }
    case Control::Rpc_ReportManager_removeReport: {
        reportManager->removeReport(p.args.value(0).toInt());
        // A control client waits for the result
        r.ok = true;
        r.isSendResult = true;
        return true;
    }
    case Control::Rpc_ReportManager_reportCreated: {
        // The master's own notification
        if (Fort::settings()->isMaster())
            return false;

        emit reportManager->reportCreated(p.args.value(0).toInt(), p.args.value(1).toBool());
        return true;
    }
    default:
        return false;
    }
}

void ReportManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto reportManager = Fort::reportManager();

    connect(reportManager, &ReportManager::reportCreated, rpcManager, [=](int reportId, bool ok) {
        rpcManager->invokeOnClients(Control::Rpc_ReportManager_reportCreated, { reportId, ok });
    });
}
