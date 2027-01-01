#include "controlcommanddns.h"

#include <QPointer>

#include <dns/dnsserverstest.h>
#include <dns/dnsutil.h>

#include <conf/inioptions.h>
#include <control/controlworker.h>
#include <dns/dnsmanager.h>
#include <fortglobal.h>

#include "controlcommandmanager.h"
#include "controlcommandutil.h"

using namespace Fort;

namespace {

// Of each of the 3 waits: over DnsServersTest's timeout, a client's one included
inline constexpr int testResultWaitMsecs = 2 * 1000;

// By DnsForwarderStatus::Status
inline constexpr const char *statusNames[] = {
    "off",
    "started",
    "checking",
    "nrpt-error",
    "queries-not-received",
    "mixed-servers",
    "invalid-servers",
    "listen-error",
    "zones-error",
    "block-zones-error",
    "block-zones-not-updated",
    "unsupported-servers",
    "no-adapters-servers",
    "proxy-dns-no-servers",
    "proxy-dns-no-events",
};

static_assert(std::size(statusNames) == DnsForwarderStatus::StatusCount);

bool reportStatus(ProcessCommandResult &r)
{
    auto dnsManager = Fort::dnsManager();
    if (!dnsManager) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotRunning, "The DNS Forwarder runs only with the service");
    }

    const DnsForwarderStatus &status = dnsManager->status();

    r.commandResult = Control::CommandResult(Control::CommandResultBase + status.status);

    r.errorMessage = statusNames[status.status];

    if (!status.errorMessage.isEmpty()) {
        r.errorMessage += ": " + status.errorMessage;
    }

    return true;
}

QString serverStatusText(const DnsServerResult &result)
{
    switch (result.status) {
    case DnsServerResult::StatusTimeout:
        return "timeout";
    case DnsServerResult::StatusLoop:
        return "loop";
    case DnsServerResult::StatusInvalid:
        return "invalid server";
    case DnsServerResult::StatusMixed:
        return "mixed protocols";
    case DnsServerResult::StatusUnsupported:
        return "unsupported protocol";
    default:
        return {};
    }
}

QString serverResultText(const DnsServerResult &result)
{
    switch (result.status) {
    case DnsServerResult::StatusAnswered:
        return DnsUtil::rcodeText(result.rcode) + QString(" %1 ms").arg(result.msecs);
    case DnsServerResult::StatusFailed:
        return "error: " + result.error;
    default:
        return serverStatusText(result);
    }
}

void sendTestResult(ControlWorker *w, quint32 requestId, const DnsServersTest *test)
{
    ProcessCommandResult r;
    r.ok = true;

    const QString text = test->resultLines(&serverResultText, "adapters").join('\n');

    if (test->isAllNoError()) {
        r.errorMessage = text;
    } else {
        ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, text);
    }

    ControlCommandManager::sendResult(w, requestId, r);
}

bool testServers(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto dnsManager = Fort::dnsManager();
    if (!dnsManager) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotRunning, "The servers are tested only with the service");
    }

    const QPointer<ControlWorker> w = p.worker;
    const quint32 requestId = p.requestId;

    DnsServersTest *test = dnsManager->createServersTest(ini().dnsServers(), dnsManager);

    QObject::connect(test, &DnsServersTest::finished, test, [=] {
        if (w) {
            sendTestResult(w, requestId, test);
        }
        test->deleteLater();
    });

    r.isResultDeferred = true;

    test->start();

    return true;
}

}

bool ControlCommandDns::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (isReportAction(args) || args.value(0).toString() == "test")
        return true;

    r.errorMessage = "Usage: dns test|report";
    return false;
}

bool ControlCommandDns::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return isReportAction(p.args) ? reportStatus(r) : testServers(p, r);
}

bool ControlCommandDns::isReadOnly(const QVariantList &args) const
{
    return isReportAction(args);
}

int ControlCommandDns::resultWaitMsecs(const QVariantList &args) const
{
    return (args.value(0).toString() == "test") ? testResultWaitMsecs
                                                : ControlCommandBase::resultWaitMsecs(args);
}
