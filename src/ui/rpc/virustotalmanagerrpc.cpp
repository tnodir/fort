#include "virustotalmanagerrpc.h"

#include <utility>

#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

namespace {

bool processVirusTotalManager_checkFinished(const ProcessCommandArgs &p)
{
    // The service's answer only: a client can't pass its own one to the others
    auto virusTotalManager = qobject_cast<VirusTotalManagerRpc *>(Fort::virusTotalManager());
    if (!virusTotalManager)
        return false;

    virusTotalManager->onCheckFinished(p.args.value(0).toString(),
            VirusTotalManagerRpc::varListToReport(p.args.value(1).toList()));

    return true;
}

}

VirusTotalManagerRpc::VirusTotalManagerRpc(QObject *parent) : VirusTotalManager({}, parent) { }

void VirusTotalManagerRpc::setUp()
{
    // The service's answers won't come
    auto rpcManager = Fort::dependency<RpcManager>();

    connect(rpcManager->client(), &ControlWorker::disconnected, this,
            &VirusTotalManagerRpc::failAllChecks);
}

void VirusTotalManagerRpc::checkFile(const QString &appPath, bool refresh)
{
    // The waited check is asked for again too: its request may be lost
    m_checkedPaths.insert(appPath);

    if (rpcManager()->callOnServer(Control::Rpc_VirusTotalManager_checkFile, { appPath, refresh }))
        return;

    // The service is busy: its answer is waited for further
    if (rpcManager()->isResultTimedOut())
        return;

    // The service's refusal has no message
    const QString errorText = rpcManager()->errorMessage();

    failCheck(appPath,
            errorText.isEmpty() ? VirusTotalReport::StatusRefused : VirusTotalReport::StatusError,
            errorText);
}

void VirusTotalManagerRpc::onCheckFinished(const QString &appPath, const VirusTotalReport &report)
{
    m_checkedPaths.remove(appPath);

    emit checkFinished(appPath, report);
}

void VirusTotalManagerRpc::failCheck(
        const QString &appPath, VirusTotalReport::Status status, const QString &errorText)
{
    // It may be answered or failed already
    if (!m_checkedPaths.contains(appPath))
        return;

    onCheckFinished(appPath, { .status = status, .errorText = errorText });
}

void VirusTotalManagerRpc::failAllChecks()
{
    const auto appPaths = m_checkedPaths;

    for (const QString &appPath : appPaths) {
        failCheck(
                appPath, VirusTotalReport::StatusError, RpcManager::tr("Service isn't available."));
    }
}

QVariantList VirusTotalManagerRpc::reportToVarList(const VirusTotalReport &report)
{
    return { int(report.status), report.maliciousCount, report.suspiciousCount, report.totalCount,
        report.analysisTime, report.checkTime, report.retryTime, report.errorText };
}

VirusTotalReport VirusTotalManagerRpc::varListToReport(const QVariantList &v)
{
    VirusTotalReport report;
    report.status = VirusTotalReport::Status(v.value(0).toInt());
    report.maliciousCount = quint16(v.value(1).toUInt());
    report.suspiciousCount = quint16(v.value(2).toUInt());
    report.totalCount = quint16(v.value(3).toUInt());
    report.analysisTime = v.value(4).toLongLong();
    report.checkTime = v.value(5).toLongLong();
    report.retryTime = v.value(6).toLongLong();
    report.errorText = v.value(7).toString();

    return report;
}

bool VirusTotalManagerRpc::processServerCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    switch (p.command) {
    case Control::Rpc_VirusTotalManager_checkFile: {
        Fort::virusTotalManager()->checkFile(p.args.value(0).toString(), p.args.value(1).toBool());
        r.ok = true;
        r.isSendResult = true;
        return true;
    }
    case Control::Rpc_VirusTotalManager_checkFinished: {
        return processVirusTotalManager_checkFinished(p);
    }
    default:
        return false;
    }
}

void VirusTotalManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    connect(Fort::virusTotalManager(), &VirusTotalManager::checkFinished, rpcManager,
            [=](const QString &appPath, const VirusTotalReport &report) {
                rpcManager->invokeOnClients(Control::Rpc_VirusTotalManager_checkFinished,
                        { appPath, QVariant(reportToVarList(report)) });
            });
}
