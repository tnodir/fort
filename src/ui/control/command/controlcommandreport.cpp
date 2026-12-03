#include "controlcommandreport.h"

#include <memory>

#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <report/reportmanager.h>
#include <util/startuputil.h>

#include "controlcommandmanager.h"
#include "controlcommandutil.h"

using namespace Fort;

namespace {

// Over the report's usual creation: each of its commands is killed after a minute
inline constexpr int reportResultWaitMsecs = 5 * 60 * 1000;

QString reportFilePath(const QVariantList &args)
{
    return ControlCommandUtil::clientFilePath(args.value(0).toString());
}

bool checkReportUsage(const QVariantList &args, ProcessCommandResult &r)
{
    if (!args.value(0).toString().isEmpty())
        return true;

    r.errorMessage = "Usage: report <file-path>";
    return false;
}

// The result's text is the created report's id
void sendReportResult(ControlWorker *w, quint32 requestId, int reportId, bool ok)
{
    ProcessCommandResult r;
    r.ok = ok;
    r.errorMessage = ok ? QString::number(reportId) : "Cannot create the report";

    ControlCommandManager::sendResult(w, requestId, r);
}

void startReportResult(const ProcessCommandArgs &p, int reportId)
{
    const auto conn = std::make_shared<QMetaObject::Connection>();

    *conn = QObject::connect(Fort::reportManager(), &ReportManager::reportCreated, p.worker,
            [=, w = p.worker, requestId = p.requestId](int createdId, bool ok) {
                if (createdId != reportId)
                    return;

                QObject::disconnect(*conn);
                sendReportResult(w, requestId, reportId, ok);
            });
}

bool createReport(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const int reportId = Fort::reportManager()->createReport();

    if (reportId == ReportManager::ReportBusy) {
        r.errorMessage = "Cannot start the report: another one is being created";
        return false;
    }

    if (reportId == ReportManager::ReportFailed) {
        r.errorMessage = "Cannot create the report";
        return false;
    }

    startReportResult(p, reportId);

    r.isResultDeferred = true;

    return true;
}

bool createLocalReport(const QVariantList &args, ProcessCommandResult &r)
{
    if (!ReportManager::createLocalReport(reportFilePath(args))) {
        r.errorMessage = "Cannot create the report";
        return false;
    }

    return true;
}

}

bool ControlCommandReport::processCommandClient(
        Control::Command command, QVariantList &args, ProcessCommandResult &r) const
{
    if (!checkReportUsage(args, r))
        return false;

    // Without the running service the client creates the report itself:
    // the running UI process has no more rights, if any is running at all
    if (settings()->hasService() && StartupUtil::isServiceRunning()) {
        return ControlCommandBase::processCommandClient(command, args, r);
    }

    return createLocalReport(args, r);
}

bool ControlCommandReport::processClientResult(
        const QVariantList &args, ProcessCommandResult &r) const
{
    bool idOk = false;
    const int reportId = r.errorMessage.toInt(&idOk);

    r.errorMessage.clear();

    if (!idOk) {
        r.errorMessage = "Invalid report";
        return false;
    }

    const bool ok = ReportManager::copyReport(reportId, reportFilePath(args));

    controlManager()->postCommand(Control::Rpc_ReportManager_removeReport, { reportId });

    if (!ok) {
        r.errorMessage = "Cannot save the report";
        return false;
    }

    return true;
}

bool ControlCommandReport::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    if (!checkReportUsage(p.args, r))
        return false;

    if (!ControlCommandUtil::checkCommandActionPassword(r, /*action=*/0))
        return false;

    return createReport(p, r);
}

int ControlCommandReport::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return reportResultWaitMsecs;
}
