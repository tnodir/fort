#include "reportmanager.h"

#include <QDateTime>
#include <QDir>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QThread>

#include <fortglobal.h>
#include <fortsettings.h>
#include <util/fileutil.h>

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

    builder.addDriverEvents();
    builder.addWfpState();
    builder.addSystemInfo();
    builder.addPermissions(report.permissionPaths);

    return builder.close();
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

ReportManager::ReportManager(QObject *parent) : QObject(parent) { }

void ReportManager::setUp()
{
    removeReports(QDateTime::currentDateTime());
}

void ReportManager::tearDown()
{
    m_cancel.cancel();

    waitReportThread();
}

bool ReportManager::copyReport(int reportId, const QString &filePath)
{
    if (!copyClientReport(clientReport(reportFilePath(reportId), filePath))) {
        qCWarning(LC) << "Cannot copy the report to:" << filePath;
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
