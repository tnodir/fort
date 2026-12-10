#include "appfilemanager.h"

#include <QLoggingCategory>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <driver/drivercommon.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <log/logentryprocexit.h>
#include <log/logentryprocsign.h>
#include <log/logentryprocstart.h>
#include <util/conf/confbuffer.h>
#include <util/fileutil.h>

#include "appinfomanager.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("appInfo.appFile");

// The connections wait for the file's check, then go on as by a changed file till it ends
inline constexpr int FILE_CHECK_TIMEOUT_MSECS = 5000;

// The file can't be identified: its connections go as by a changed file, if its Program checks it
inline constexpr FORT_APP_FILE unverifiedFile = { .changed = 1, .publisher_id = 0 };

bool isSameAnswer(FORT_APP_FILE a, FORT_APP_FILE b)
{
    return a.changed == b.changed && a.publisher_id == b.publisher_id;
}

// Without the process's file identity or the file's USN, the path's current file is taken
bool isFileKeyMatched(const AppFileKey &procKey, const AppFileKey &fileKey)
{
    if (procKey.fileId == 0 || !fileKey.isValid())
        return true;

    return procKey.isSameContent(fileKey);
}

IniOptions::FileChangeAskMode iniFileChangeAskMode()
{
    return IniOptions::FileChangeAskMode(ini().fileChangeAskMode());
}

// The answer doesn't confirm the path's Program, as the driver's fort_conf_app_file_check()
bool isAppMismatched(const App &app, FORT_APP_FILE answer)
{
    if (app.publisherId != 0 && app.publisherId != answer.publisher_id)
        return true;

    return answer.changed && app.hasSnapshotCheck();
}

}

AppFileManager::AppFileManager(QObject *parent) : QObject(parent), m_sendTimer(/*interval=*/0)
{
    m_clock.start();

    m_timeoutTimer.setSingleShot(true);

    connect(&m_recheckTimer, &QTimer::timeout, this, &AppFileManager::recheckProcs);
    connect(&m_sendTimer, &QTimer::timeout, this, &AppFileManager::sendAnswers);
    connect(&m_timeoutTimer, &QTimer::timeout, this, &AppFileManager::checkTimeouts);
}

FORT_APP_FILE AppFileManager::fileAnswer(const AppFileSnapshot &file, const App &app) const
{
    const bool changed =
            app.hasSnapshotCheck() && file.isChanged(app.fileSnapshot, m_fileChangeAskMode);
    const quint16 publisherId =
            !file.signer.isEmpty() ? confAppManager()->publisherIdBySigner(file.signer) : 0;

    return { .changed = changed, .publisher_id = publisherId };
}

void AppFileManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confAppManager = Fort::dependency<ConfAppManager>();
    auto appInfoManager = Fort::dependency<AppInfoManager>();

    connect(appInfoManager, &AppInfoManager::lookupInfoFinished, this,
            &AppFileManager::handleFinishedInfoLookup);

    connect(confAppManager, &ConfAppManager::appsChanged, this, &AppFileManager::handleAppsChanged);
    connect(confAppManager, &ConfAppManager::appsDriverUpdated, this,
            &AppFileManager::handleAppsChanged);

    m_fileChangeAskMode = iniFileChangeAskMode();

    connect(confManager, &ConfManager::iniChanged, this, &AppFileManager::setupByConfIni);
}

void AppFileManager::tearDown()
{
    confManager()->disconnect(this);
    appInfoManager()->disconnect(this);
    confAppManager()->disconnect(this);
}

void AppFileManager::logProcStart(const LogEntryProcStart &entry)
{
    const auto &appPaths = checkFileAppPaths();
    if (appPaths.isEmpty())
        return;

    const QString path = entry.path();

    // Check the file before its first connection, or take its first snapshot
    if (appPaths.contains(FileUtil::normalizePath(path))) {
        lookupFile(path);
    }
}

void AppFileManager::logProcSign(const LogEntryProcSign &entry)
{
    const quint32 pid = entry.pid();

    removeProc(pid);

    AppFileProc &proc = m_procs[pid];
    proc.createTime = entry.createTime();
    proc.fileKey = {
        .volumeSerial = entry.volumeSerial(),
        .usn = entry.usn(),
        .fileId = entry.fileId(),
    };
    proc.path = entry.path();

    m_pathPids.insert(proc.path, pid);

    // The file open for writing may change after its check
    if (entry.writable()) {
        setProcUnverified(pid, proc);
        return;
    }

    startWaiting(proc);
}

void AppFileManager::logProcExit(const LogEntryProcExit &entry)
{
    removeProc(entry.pid());
}

void AppFileManager::handleFinishedInfoLookup(const QString &appPath, const AppInfo &appInfo)
{
    if (m_lookupPaths.remove(appPath)) {
        takeFirstSnapshot(appPath, appInfo);
    }

    const auto pids = m_pathPids.values(appPath);

    for (const quint32 pid : pids) {
        AppFileProc &proc = m_procs[pid];

        if (proc.state == AppFileProc::StateWaiting) {
            checkProcFile(pid, proc, appInfo);
        }
    }
}

void AppFileManager::handleAppsChanged()
{
    m_checkFileAppPathsLoaded = false;

    m_recheckTimer.startTrigger();
}

void AppFileManager::setupByConfIni()
{
    const auto askMode = iniFileChangeAskMode();
    if (m_fileChangeAskMode == askMode)
        return;

    m_fileChangeAskMode = askMode;

    m_recheckTimer.startTrigger();
}

void AppFileManager::checkTimeouts()
{
    const qint64 now = m_clock.elapsed();
    qint64 nextDeadline = 0;

    for (auto it = m_procs.begin(); it != m_procs.end(); ++it) {
        AppFileProc &proc = it.value();
        if (!proc.isWaitingAnswer())
            continue;

        if (proc.deadline <= now) {
            qCDebug(LC) << "File check timeout:" << it.key() << proc.path;

            setProcUnverifiedAnswer(it.key(), proc);
        } else if (nextDeadline == 0 || proc.deadline < nextDeadline) {
            nextDeadline = proc.deadline;
        }
    }

    if (nextDeadline != 0) {
        m_timeoutTimer.start(nextDeadline - now);
    }
}

void AppFileManager::recheckProcs()
{
    QHash<QString, App> apps;

    for (auto it = m_procs.begin(); it != m_procs.end(); ++it) {
        AppFileProc &proc = it.value();
        if (proc.state != AppFileProc::StateChecked)
            continue;

        auto appIt = apps.find(proc.path);
        if (appIt == apps.end()) {
            appIt = apps.insert(proc.path, confAppManager()->appByPath(proc.path));
        }

        checkProc(it.key(), proc, appIt.value());
    }
}

void AppFileManager::sendAnswers()
{
    QVector<FORT_PROC_PUBLISHER> procs;
    procs.reserve(m_sendPids.size());

    for (const quint32 pid : std::as_const(m_sendPids)) {
        const auto it = m_procs.constFind(pid);
        if (it == m_procs.constEnd())
            continue;

        procs.append({
                .app_file = it->answer,
                .process_id = pid,
                .create_time = it->createTime,
        });
    }

    m_sendPids.clear();

    if (procs.isEmpty())
        return;

    ConfBuffer confBuf;
    confBuf.writeProcPublishers(procs);

    auto driverManager = Fort::driverManager();

    if (!driverManager->writePending(confBuf.buffer(), DriverCommon::ioctlSetProcPublisher())) {
        qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();
    }
}

void AppFileManager::removeProc(quint32 pid)
{
    const auto it = m_procs.constFind(pid);
    if (it == m_procs.constEnd())
        return;

    m_pathPids.remove(it->path, pid);
    m_procs.erase(it);

    m_sendPids.remove(pid);
}

void AppFileManager::lookupFile(const QString &path)
{
    if (m_lookupPaths.contains(path))
        return;

    m_lookupPaths.insert(path);

    appInfoManager()->lookupAppInfo(path);
}

// Trust on first use: the file of a Program without a snapshot, as its process starts
void AppFileManager::takeFirstSnapshot(const QString &appPath, const AppInfo &appInfo)
{
    const QString path = FileUtil::normalizePath(appPath);
    if (checkFileAppPaths().value(path, /*hasSnapshot=*/true))
        return;

    const AppFileSnapshot snapshot = appInfo.fileSnapshot();
    if (snapshot.hash.isEmpty())
        return; // The file isn't read

    App app = confAppManager()->appByPath(path);
    if (!app.isValid())
        return;

    // Another publisher's file
    if (isAppMismatched(app, fileAnswer(snapshot, app)))
        return;

    app.fileSnapshot = snapshot;

    if (!confAppManager()->updateAppFileSnapshot(app)) {
        qCWarning(LC) << "Snapshot update error:" << path;
    }
}

void AppFileManager::startWaiting(AppFileProc &proc)
{
    proc.deadline = m_clock.elapsed() + FILE_CHECK_TIMEOUT_MSECS;

    if (!m_timeoutTimer.isActive()) {
        m_timeoutTimer.start(FILE_CHECK_TIMEOUT_MSECS);
    }

    lookupFile(proc.path);
}

void AppFileManager::checkProcFile(quint32 pid, AppFileProc &proc, const AppInfo &appInfo)
{
    if (!isFileKeyMatched(proc.fileKey, appInfo.fileKey)) {
        checkProcFileMismatch(pid, proc);
        return;
    }

    proc.file = appInfo.fileSnapshot();

    checkProc(pid, proc, confAppManager()->appByPath(proc.path));
}

void AppFileManager::checkProcFileMismatch(quint32 pid, AppFileProc &proc)
{
    // The info may be of the path's former file: look up its current one
    if (!proc.lookedUpAgain) {
        proc.lookedUpAgain = true;
        lookupFile(proc.path);
        return;
    }

    // The path's file isn't the process's one
    setProcUnverified(pid, proc);
}

void AppFileManager::checkProc(quint32 pid, AppFileProc &proc, const App &app)
{
    const FORT_APP_FILE answer = fileAnswer(proc.file, app);

    alertProcApp(proc, app, answer);

    proc.state = AppFileProc::StateChecked;

    setProcAnswer(pid, proc, answer);
}

// The process's mismatch is alerted once, till its file confirms the Program
void AppFileManager::alertProcApp(AppFileProc &proc, const App &app, FORT_APP_FILE answer)
{
    const bool mismatched = isAppMismatched(app, answer);

    if (mismatched && !proc.alerted) {
        confAppManager()->addAlertedApp(app.appId);
    }

    proc.alerted = mismatched;
}

void AppFileManager::setProcUnverified(quint32 pid, AppFileProc &proc)
{
    proc.state = AppFileProc::StateUnverified;

    setProcUnverifiedAnswer(pid, proc);
}

void AppFileManager::setProcUnverifiedAnswer(quint32 pid, AppFileProc &proc)
{
    alertProcApp(proc, confAppManager()->appByPath(proc.path), unverifiedFile);

    setProcAnswer(pid, proc, unverifiedFile);
}

void AppFileManager::setProcAnswer(quint32 pid, AppFileProc &proc, FORT_APP_FILE answer)
{
    if (proc.answered && isSameAnswer(proc.answer, answer))
        return;

    proc.answered = true;
    proc.answer = answer;

    m_sendPids.insert(pid);
    m_sendTimer.startTrigger();
}

const QHash<QString, bool> &AppFileManager::checkFileAppPaths()
{
    if (!m_checkFileAppPathsLoaded) {
        m_checkFileAppPathsLoaded = true;
        m_checkFileAppPaths = confAppManager()->checkFileAppPaths();
    }

    return m_checkFileAppPaths;
}
