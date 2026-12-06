#include "reportmanager.h"

#include <QDateTime>
#include <QDir>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QThread>

#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/windowmanager.h>
#include <util/fileutil.h>
#include <util/osutil.h>

using namespace Fort;

namespace {

const QLoggingCategory LC("report");

// A client copies its report at once: an older one is left by a failed client
inline constexpr int oldReportSecs = 10 * 60;

struct MasterReport
{
    QString filePath;
    QString logsPath;
    QString logsFolderName;
    QString driverLogsPath;
    QString userLogsPath;
    QStringList permissionPaths;
};

// Taken in the main thread: the IoC container isn't available in another one
struct ClientReport
{
    bool addUserFiles = false;
    QString reportFilePath;
    QString filePath;
    QString userLogsPath;
    QStringList permissionPaths;
};

MasterReport masterReport(const QString &filePath)
{
    const auto settings = Fort::settings();
    const bool hasService = settings->hasService();

    // A control client creating the report itself takes the service's logs from its profile
    return {
        .filePath = filePath,
        .logsPath = settings->isMaster() ? settings->logsPath() : settings->profileLogsPath(),
        .logsFolderName = hasService ? "ServiceLogs" : "UserLogs",
        // The driver scripts write their log into the installed service's default logs folder,
        // also for the portable version
        .driverLogsPath = FortSettings::programDataPath() + "logs/",
        .permissionPaths = { FileUtil::appBinLocation(), settings->profilePath(),
                settings->statPath(), settings->cachePath(), settings->userPath(),
                settings->logsPath(), settings->updatePath() },
    };
}

bool buildMasterReport(const MasterReport &report, ReportCancel *cancel = nullptr)
{
    ReportBuilder builder(report.filePath, /*nameSuffix=*/ {}, cancel);

    if (!builder.create())
        return false;

    builder.addLogs(report.logsPath, report.logsFolderName);

    builder.addDriverLogs(report.driverLogsPath);

    if (!report.userLogsPath.isEmpty()) {
        builder.addLogs(report.userLogsPath, "UserLogs");
    }

    builder.addDriverEvents();
    builder.addServiceEvents();
    builder.addWfpState();
    builder.addSystemInfo();
    builder.addPermissions(report.permissionPaths);

    return builder.close();
}

MasterReport localReport(const QString &filePath)
{
    const auto settings = Fort::settings();

    MasterReport report = masterReport(filePath);

    if (settings->hasServiceLogsPath()) {
        report.userLogsPath = settings->logsPath();
    }

    return report;
}

ClientReport clientReport(const QString &reportFilePath, const QString &filePath)
{
    const auto settings = Fort::settings();

    ClientReport report = { .reportFilePath = reportFilePath, .filePath = filePath };

    // Else the master's report has the user's files
    if (settings->hasService()) {
        report.addUserFiles = true;
        report.userLogsPath = settings->hasServiceLogsPath() ? settings->logsPath() : QString();
        report.permissionPaths = { settings->userPath(), settings->logsPath() };
    }

    return report;
}

bool appendClientReport(const ClientReport &report, const QString &filePath)
{
    ReportBuilder builder(filePath, "-user");

    if (!builder.openAppend())
        return false;

    if (!report.userLogsPath.isEmpty()) {
        builder.addLogs(report.userLogsPath, "UserLogs");
    }

    builder.addPermissions(report.permissionPaths);

    return builder.close();
}

// Writes the file by a temporary one in its folder: an existing file stays on a failure
template<typename WriteFunc>
bool writeByTempFile(const QString &filePath, WriteFunc writeFile)
{
    const QString tempFilePath =
            filePath + '.' + QString::number(QRandomGenerator::global()->generate(), 16) + ".tmp";

    if (writeFile(tempFilePath) && FileUtil::renameFile(tempFilePath, filePath))
        return true;

    FileUtil::removeFile(tempFilePath);
    return false;
}

bool copyClientReport(const ClientReport &report)
{
    return writeByTempFile(report.filePath, [&](const QString &tempFilePath) {
        return FileUtil::copyFile(report.reportFilePath, tempFilePath)
                && (!report.addUserFiles || appendClientReport(report, tempFilePath));
    });
}

void waitThread(QThread *&thread)
{
    if (!thread)
        return;

    thread->wait();

    delete thread;
    thread = nullptr;
}

}

ReportManager::ReportManager(QObject *parent) : QObject(parent)
{
    // The RPC client gets the notification while waiting for the id of createReport()
    connect(this, &ReportManager::reportCreated, this, &ReportManager::onReportCreated,
            Qt::QueuedConnection);
}

void ReportManager::setUp()
{
    removeReports(QDateTime::currentDateTime());
}

void ReportManager::tearDown()
{
    m_cancel.cancel();

    waitReportThread();
    waitThread(m_copyThread);
}

bool ReportManager::copyReport(int reportId, const QString &filePath)
{
    if (!copyClientReport(clientReport(reportFilePath(reportId), filePath))) {
        qCWarning(LC) << "Cannot copy the report to:" << filePath;
        return false;
    }

    return true;
}

bool ReportManager::createLocalReport(const QString &filePath)
{
    const bool ok = writeByTempFile(filePath, [](const QString &tempFilePath) {
        return buildMasterReport(localReport(tempFilePath));
    });

    if (!ok) {
        qCWarning(LC) << "Cannot create the report:" << filePath;
        return false;
    }

    return true;
}

int ReportManager::createReport()
{
    if (m_reportThread)
        return ReportBusy;

    if (!FileUtil::makePath(reportsPath())) {
        qCWarning(LC) << "Cannot create the reports folder:" << reportsPath();
        return ReportFailed;
    }

    removeReports(QDateTime::currentDateTime().addSecs(-oldReportSecs));

    const int reportId = ++m_lastReportId;
    const MasterReport report = masterReport(reportFilePath(reportId));

    m_reportThread =
            QThread::create([=, this] { m_reportOk = buildMasterReport(report, &m_cancel); });

    connect(m_reportThread, &QThread::finished, this, &ReportManager::finishReport);

    m_reportThread->start();

    return reportId;
}

void ReportManager::removeReport(int reportId)
{
    if (reportId <= ReportBusy)
        return;

    FileUtil::removeFile(reportFilePath(reportId));
}

void ReportManager::saveReport(const QString &filePath)
{
    if (isSaving())
        return;

    setSaveFilePath(filePath);

    const int reportId = createReport();

    if (reportId == ReportBusy) {
        setSaveFilePath({});
        windowManager()->showErrorBox(tr("Another report archive is being created"));
        return;
    }

    if (reportId == ReportFailed) {
        finishSave(/*ok=*/false);
        return;
    }

    m_saveReportId = reportId;
}

void ReportManager::resetSaving()
{
    // The copying of the created report goes on
    if (!isSaving() || m_copyThread)
        return;

    finishSave(/*ok=*/false);
}

void ReportManager::waitReportThread()
{
    waitThread(m_reportThread);
}

void ReportManager::finishReport()
{
    // Cancelled by tearDown()
    if (!m_reportThread)
        return;

    waitReportThread();

    const int reportId = m_lastReportId;
    const QString filePath = reportFilePath(reportId);

    if (!m_reportOk) {
        qCWarning(LC) << "Cannot create the report:" << filePath;
    }

    emit reportCreated(reportId, m_reportOk);
}

void ReportManager::onReportCreated(int reportId, bool ok)
{
    if (reportId != m_saveReportId || m_copyThread)
        return;

    if (!ok) {
        finishSave(/*ok=*/false);
        return;
    }

    startCopy();
}

void ReportManager::startCopy()
{
    const ClientReport report = clientReport(reportFilePath(m_saveReportId), m_saveFilePath);

    m_copyThread = QThread::create([=, this] { m_copyOk = copyClientReport(report); });

    connect(m_copyThread, &QThread::finished, this, &ReportManager::finishCopy);

    m_copyThread->start();
}

void ReportManager::finishCopy()
{
    // Waited by tearDown()
    if (!m_copyThread)
        return;

    waitThread(m_copyThread);

    if (!m_copyOk) {
        qCWarning(LC) << "Cannot copy the report to:" << m_saveFilePath;
    }

    removeReport(m_saveReportId);

    finishSave(m_copyOk);
}

void ReportManager::setSaveFilePath(const QString &filePath)
{
    m_saveFilePath = filePath;

    emit savingChanged();
}

void ReportManager::finishSave(bool ok)
{
    const QString filePath = m_saveFilePath;

    m_saveReportId = ReportBusy;
    setSaveFilePath({});

    if (ok) {
        OsUtil::openFolder(filePath);
    } else {
        windowManager()->showErrorBox(tr("Cannot create the report archive"));
    }
}

QString ReportManager::reportsPath()
{
    return settings()->profilePath() + "report/";
}

QString ReportManager::reportFilePath(int reportId)
{
    return reportsPath() + "FortReport-" + QString::number(reportId) + ".zip";
}

void ReportManager::removeReports(const QDateTime &olderThan)
{
    const QDir dir(reportsPath());

    const QFileInfoList fileInfos = dir.entryInfoList(QDir::Files);

    for (const QFileInfo &fi : fileInfos) {
        if (FileUtil::fileModTime(fi) < olderThan) {
            FileUtil::removeFile(fi.filePath());
        }
    }
}
