#include "rpcmanager.h"

#include <QLoggingCategory>

#include <conf/firewallconf.h>
#include <conf/rule.h>
#include <conf/zone.h>
#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/windowmanager.h>
#include <rpc/activitymanagerrpc.h>
#include <rpc/appinfomanagerrpc.h>
#include <rpc/autoupdatemanagerrpc.h>
#include <rpc/confappmanagerrpc.h>
#include <rpc/confbindmanagerrpc.h>
#include <rpc/confgroupmanagerrpc.h>
#include <rpc/confmanagerrpc.h>
#include <rpc/confproxymanagerrpc.h>
#include <rpc/confpublishermanagerrpc.h>
#include <rpc/confrulemanagerrpc.h>
#include <rpc/confscenariomanagerrpc.h>
#include <rpc/confspeedlimitmanagerrpc.h>
#include <rpc/conftimeperiodmanagerrpc.h>
#include <rpc/confzonemanagerrpc.h>
#include <rpc/conntrafmanagerrpc.h>
#include <rpc/dnsmanagerrpc.h>
#include <rpc/drivermanagerrpc.h>
#include <rpc/pendingconnmanagerrpc.h>
#include <rpc/proxymanagerrpc.h>
#include <rpc/quotamanagerrpc.h>
#include <rpc/reportmanagerrpc.h>
#include <rpc/serviceinfomanagerrpc.h>
#include <rpc/statconnmanagerrpc.h>
#include <rpc/statmanagerrpc.h>
#include <rpc/taskmanagerrpc.h>
#include <rpc/virustotalmanagerrpc.h>
#include <util/osutil.h>
#include <util/variantutil.h>

using namespace Fort;

namespace {

const QLoggingCategory LC("rpc");

void showErrorBox(const QString &text)
{
    if (text.isEmpty())
        return;

    auto windowManager = Fort::windowManager();

    QMetaObject::invokeMethod(
            windowManager, [=] { windowManager->showErrorBox(text); }, Qt::QueuedConnection);
}

inline bool sendCommandDataToClients(
        const QByteArray &commandData, const QList<ControlWorker *> &clients)
{
    bool ok = true;

    // XXX: OsUtil::setThreadIsBusy(true);

    for (ControlWorker *w : clients) {
        if (!w->isServiceClient())
            continue;

        if (!w->sendCommandData(commandData)) {
            qCWarning(LC) << "Send command error:" << w->id() << w->errorString();
            ok = false;
        }
    }

    // XXX: OsUtil::setThreadIsBusy(false);

    return ok;
}

}

RpcManager::RpcManager(QObject *parent) : QObject(parent) { }

void RpcManager::setUp()
{
    if (settings()->isService()) {
        setupServerSignals();
    } else if (settings()->hasService()) {
        setupClient();
    }
}

void RpcManager::tearDown()
{
    closeClient();
}

void RpcManager::setupServerSignals()
{
    ActivityManagerRpc::setupServerSignals(this);
    AppInfoManagerRpc::setupServerSignals(this);
    AutoUpdateManagerRpc::setupServerSignals(this);
    ConfManagerRpc::setupServerSignals(this);
    ConfAppManagerRpc::setupServerSignals(this);
    ConfPublisherManagerRpc::setupServerSignals(this);
    ConfRuleManagerRpc::setupServerSignals(this);
    ConfZoneManagerRpc::setupServerSignals(this);
    ConfGroupManagerRpc::setupServerSignals(this);
    ConfSpeedLimitManagerRpc::setupServerSignals(this);
    ConfProxyManagerRpc::setupServerSignals(this);
    ConfBindManagerRpc::setupServerSignals(this);
    ConfScenarioManagerRpc::setupServerSignals(this);
    ConfTimePeriodManagerRpc::setupServerSignals(this);
    DnsManagerRpc::setupServerSignals(this);
    DriverManagerRpc::setupServerSignals(this);
    QuotaManagerRpc::setupServerSignals(this);
    StatManagerRpc::setupServerSignals(this);
    StatConnManagerRpc::setupServerSignals(this);
    PendingConnManagerRpc::setupServerSignals(this);
    ConnTrafManagerRpc::setupServerSignals(this);
    ProxyManagerRpc::setupServerSignals(this);
    TaskManagerRpc::setupServerSignals(this);
    ReportManagerRpc::setupServerSignals(this);
    VirusTotalManagerRpc::setupServerSignals(this);
}

void RpcManager::setupClient()
{
    auto controlManager = Fort::dependency<ControlManager>();

    m_client = controlManager->newServiceClient(this);

    connect(client(), &ControlWorker::connected, this,
            [&] { invokeOnServer(Control::Rpc_RpcManager_initClient); });

    DriverManagerRpc::setupClientSignals(this);

    AppInfoManagerRpc::setupClientSignals(this);

    DnsManagerRpc::setupClientSignals(this);

    client()->setIsTryReconnect(true);
    client()->reconnectToServer();
}

void RpcManager::closeClient()
{
    if (!client())
        return;

    client()->setIsTryReconnect(false);
    client()->close();
}

bool RpcManager::waitResult(int msecs)
{
    return client()->waitResult(m_resultCommand, msecs);
}

void RpcManager::sendResult(ControlWorker *w, quint32 requestId, bool ok, const QVariantList &args)
{
    // DBG: qCDebug(LC) << "Send Result to Client: id:" << w->id() << ok << args.size();

    w->sendResult(requestId, ok, args);
}

bool RpcManager::invokeOnServer(Control::Command cmd, const QVariantList &args)
{
    return checkErrorBox(sendToServer(cmd, args));
}

bool RpcManager::doOnServer(
        Control::Command cmd, const QVariantList &args, QVariantList *resArgs, int waitMsecs)
{
    return checkErrorBox(callOnServer(cmd, args, resArgs, waitMsecs));
}

bool RpcManager::callOnServer(
        Control::Command cmd, const QVariantList &args, QVariantList *resArgs, int waitMsecs)
{
    if (!sendToServer(cmd, args))
        return false;

    m_resultRequestId = client()->lastRequestId();
    m_resultCommand = Control::CommandNone;

    const bool waited = waitResult(waitMsecs);
    const bool ok = (resultCommand() == Control::Rpc_Result_Ok);

    if (ok && resArgs) {
        *resArgs = resultArgs();
    }

    // May call the server again
    client()->processDeferredRequests();

    m_isResultTimedOut = !waited;
    m_errorMessage = waited ? QString() : tr("Service isn't responding.");

    return ok;
}

void RpcManager::invokeOnClients(Control::Command cmd, const QVariantList &args)
{
    const auto &clients = controlManager()->clients();
    if (clients.isEmpty())
        return;

    const QByteArray buffer = ControlWorker::buildCommandData(cmd, /*requestId=*/0, args);
    if (buffer.isEmpty()) {
        qCWarning(LC) << "Bad RPC command to invoke:" << cmd << args;
        return;
    }

    // DBG: qCDebug(LC) << "Invoke On Clients:" << cmd << args.size() << clients.size();

    if (!sendCommandDataToClients(buffer, clients)) {
        qCWarning(LC) << "Invoke on clients error:" << cmd << args;
    }
}

bool RpcManager::sendToServer(Control::Command cmd, const QVariantList &args)
{
    m_isResultTimedOut = false;
    m_errorMessage.clear();

    if (!client()->isConnected() && !client()->reconnectToServer()) {
        m_errorMessage = tr("Service isn't available.");
        return false;
    }

    if (!client()->sendCommand(cmd, args)) {
        m_errorMessage = tr("Service isn't responding.");
        return false;
    }

    return true;
}

bool RpcManager::checkErrorBox(bool ok) const
{
    if (!ok) {
        showErrorBox(errorMessage());
    }
    return ok;
}

bool RpcManager::checkClientValidated(ControlWorker *w) const
{
    return !settings()->isPasswordRequired() || w->isClientValidated();
}

void RpcManager::initClientOnServer(ControlWorker *w) const
{
    w->setIsServiceClient(true);

    AutoUpdateManagerRpc::processInitClient(w);
    DnsManagerRpc::processInitClient(w);
    DriverManagerRpc::processInitClient(w);
    PendingConnManagerRpc::processInitClient(w);
    ProxyManagerRpc::processInitClient(w);
}

bool RpcManager::processCommandRpc(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    switch (p.command) {
    case Control::Rpc_Result_Ok:
    case Control::Rpc_Result_Error: {
        // Skip the late result of a previous request
        if (p.requestId == m_resultRequestId) {
            m_resultCommand = p.command;
            m_resultArgs = p.args;
        }
        return true;
    }
    case Control::Rpc_RpcManager_initClient: {
        initClientOnServer(p.worker);
        return true;
    }
    default:
        return processManagerRpc(p, r);
    }
}

static const processCommand_func processManager_funcList[] = {
    &ActivityManagerRpc::processServerCommand, // Control::Rpc_ActivityManager,
    &AppInfoManagerRpc::processServerCommand, // Control::Rpc_AppInfoManager,
    &AutoUpdateManagerRpc::processServerCommand, // Control::Rpc_AutoUpdateManager,
    &ConfManagerRpc::processServerCommand, // Control::Rpc_ConfManager,
    &ConfAppManagerRpc::processServerCommand, // Control::Rpc_ConfAppManager,
    &ConfPublisherManagerRpc::processServerCommand, // Control::Rpc_ConfPublisherManager,
    &ConfRuleManagerRpc::processServerCommand, // Control::Rpc_ConfRuleManager,
    &ConfZoneManagerRpc::processServerCommand, // Control::Rpc_ConfZoneManager,
    &ConfGroupManagerRpc::processServerCommand, // Control::Rpc_ConfGroupManager,
    &ConfSpeedLimitManagerRpc::processServerCommand, // Control::Rpc_ConfSpeedLimitManager,
    &ConfProxyManagerRpc::processServerCommand, // Control::Rpc_ConfProxyManager,
    &ConfBindManagerRpc::processServerCommand, // Control::Rpc_ConfBindManager,
    &ConfScenarioManagerRpc::processServerCommand, // Control::Rpc_ConfScenarioManager,
    &ConfTimePeriodManagerRpc::processServerCommand, // Control::Rpc_ConfTimePeriodManager,
    &DnsManagerRpc::processServerCommand, // Control::Rpc_DnsManager,
    &DriverManagerRpc::processServerCommand, // Control::Rpc_DriverManager,
    &QuotaManagerRpc::processServerCommand, // Control::Rpc_QuotaManager,
    &StatManagerRpc::processServerCommand, // Control::Rpc_StatManager,
    &StatConnManagerRpc::processServerCommand, // Control::Rpc_StatConnManager,
    &PendingConnManagerRpc::processServerCommand, // Control::Rpc_PendingConnManager,
    &ConnTrafManagerRpc::processServerCommand, // Control::Rpc_ConnTrafManager,
    &ProxyManagerRpc::processServerCommand, // Control::Rpc_ProxyManager,
    &ServiceInfoManagerRpc::processServerCommand, // Control::Rpc_ServiceInfoManager,
    &TaskManagerRpc::processServerCommand, // Control::Rpc_TaskManager,
    &ReportManagerRpc::processServerCommand, // Control::Rpc_ReportManager,
    &VirusTotalManagerRpc::processServerCommand, // Control::Rpc_VirusTotalManager,
};

bool RpcManager::processManagerRpc(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (commandRequiresValidation(p.command) && !checkClientValidated(p.worker)) {
        r.errorMessage = "Client is not validated";
        r.isSendResult = true;
        return false;
    }

    const Control::RpcManager rpcManager = Control::managerByCommand(p.command);

    if (rpcManager < Control::Rpc_ActivityManager || rpcManager > Control::Rpc_VirusTotalManager) {
        r.errorMessage = "Unknown command";
        return false;
    }

    const int funcIndex = rpcManager - Control::Rpc_ActivityManager;
    const processCommand_func func = processManager_funcList[funcIndex];

    return func(p, r);
}
