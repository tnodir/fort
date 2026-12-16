#include "appfilemanager.h"

#include <QLoggingCategory>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <conf/publisher.h>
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

// The connections wait for the file's check, then go on as by an unverified file till it ends.
// A big file is hashed for seconds, one worker checks the files in turn: the limit is of a hung one
inline constexpr int FILE_CHECK_TIMEOUT_MSECS = 60000;

// The file can't be identified: its Program doesn't match it, if the Program checks it
inline constexpr FORT_APP_FILE unverifiedFile = { .unverified = 1 };

bool isSameAnswer(FORT_APP_FILE a, FORT_APP_FILE b)
{
    return a.changed == b.changed && a.unverified == b.unverified
            && a.publisher_id == b.publisher_id;
}

// The Program as the driver checks the process's file: the inherited name's snapshot isn't its file
App procCheckedApp(App app, bool inherited)
{
    if (inherited) {
        app.checkFileChanges = false;
    }

    return app;
}

// Without the process's or the file's ID, the path's current file is taken.
// The process's image file can't be written while it runs: a later USN is of its metadata.
bool isFileKeyMatched(const AppFileKey &procKey, const AppFileKey &fileKey)
{
    if (procKey.fileId == 0 || fileKey.fileId == 0)
        return true;

    return procKey.isSameFile(fileKey);
}

IniOptions::FileChangeAskMode iniFileChangeAskMode()
{
    return IniOptions::FileChangeAskMode(ini().fileChangeAskMode());
}

}

AppFileManager::AppFileManager(QObject *parent) :
    QObject(parent), m_checkTimeoutMsecs(FILE_CHECK_TIMEOUT_MSECS), m_sendTimer(/*interval=*/0)
{
    m_clock.start();

    m_timeoutTimer.setSingleShot(true);

    connect(&m_recheckTimer, &QTimer::timeout, this, &AppFileManager::recheckProcs);
    connect(&m_sendTimer, &QTimer::timeout, this, &AppFileManager::sendAnswers);
    connect(&m_timeoutTimer, &QTimer::timeout, this, &AppFileManager::checkTimeouts);
}

// The Program the driver found by its id (0 - none), with its snapshot of the path's file
App AppFileManager::driverApp(quint32 appId, const QString &path) const
{
    return pathApp(foundApp(appId), path);
}

// The answer to the driver for the path's file and the Program the driver found for it.
// Without a snapshot the file is taken as the first one.
FORT_APP_FILE AppFileManager::fileAnswer(
        const AppFileSnapshot &file, const QString &path, const App &app) const
{
    const bool changed = app.hasSnapshotCheck(m_fileChangeAskMode) && !app.fileSnapshot.isEmpty()
            && file.isChanged(app.fileSnapshot, m_fileChangeAskMode);

    return { .changed = changed, .publisher_id = filePublisherId(file, path, app) };
}

// An excluded file is as unsigned for the publishers' Programs, unless the driver found a Program
quint16 AppFileManager::filePublisherId(
        const AppFileSnapshot &file, const QString &path, const App &app) const
{
    if (file.signer.isEmpty())
        return 0;

    if (!app.isValid() && Publisher::isExcludedFile(path))
        return 0;

    return confAppManager()->publisherIdBySigner(file.signer);
}

App AppFileManager::foundApp(quint32 appId) const
{
    return (appId != 0) ? confAppManager()->appById(appId) : App();
}

// A mask's files have their own snapshots
App AppFileManager::pathApp(App app, const QString &path) const
{
    if (app.isWildcard && app.isValid()) {
        app.fileSnapshot =
                confAppManager()->appFileSnapshot(app.appId, FileUtil::normalizePath(path));
    }

    return app;
}

// The Program the driver found for the process, as it checks the process's file
App AppFileManager::procApp(const AppFileProc &proc) const
{
    return procCheckedApp(driverApp(proc.appId, proc.path), proc.inherited);
}

void AppFileManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confAppManager = Fort::dependency<ConfAppManager>();
    auto appInfoManager = Fort::dependency<AppInfoManager>();

    connect(appInfoManager, &AppInfoManager::lookupInfoUrgentFinished, this,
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
    proc.inherited = entry.inherited();
    proc.appId = entry.appId();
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
        takeAppPathFirstSnapshot(appPath, appInfo);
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

    // The Programs' snapshot checks are off by the "Never" mode
    confAppManager()->updateDriverConf();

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

            // The driver's connections stop waiting; the later answer alerts
            setProcAnswer(it.key(), proc, unverifiedFile);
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
    QHash<quint32, App> apps; // by the processes' Programs

    for (auto it = m_procs.begin(); it != m_procs.end(); ++it) {
        AppFileProc &proc = it.value();
        if (proc.state != AppFileProc::StateChecked)
            continue;

        auto appIt = apps.find(proc.appId);
        if (appIt == apps.end()) {
            appIt = apps.insert(proc.appId, foundApp(proc.appId));
        }

        const App app = pathApp(appIt.value(), proc.path);

        checkProc(it.key(), proc, procCheckedApp(app, proc.inherited));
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
                .app_id = it->appId,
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

    appInfoManager()->lookupAppInfoUrgent(path);
}

// The file of an exact Program without a snapshot, as its process starts
void AppFileManager::takeAppPathFirstSnapshot(const QString &appPath, const AppInfo &appInfo)
{
    const QString path = FileUtil::normalizePath(appPath);
    if (checkFileAppPaths().value(path, /*hasSnapshot=*/true))
        return;

    App app = confAppManager()->appByPath(path);
    if (!app.isValid())
        return;

    takeFirstSnapshot(app, path, appInfo.fileSnapshot());
}

// Trust on first use: the checked file of a Program without its snapshot
void AppFileManager::takeFirstSnapshot(App &app, const QString &path, const AppFileSnapshot &file)
{
    if (file.hash.isEmpty())
        return; // The file isn't read

    saveSnapshot(app, path, file);
}

// The process's checked file as its Program's snapshot: a mask's new file or the same
// publisher's update; not on a recheck: a running process may be of the former file
void AppFileManager::takeProcSnapshot(App &app, const AppFileProc &proc)
{
    if (!app.hasSnapshotCheck(m_fileChangeAskMode))
        return;

    if (app.fileSnapshot.isEmpty()) {
        takeFirstSnapshot(app, proc.path, proc.file);
    } else if (proc.file.isUpdate(app.fileSnapshot)) {
        saveSnapshot(app, proc.path, app.fileSnapshot.updatedBy(proc.file));
    }
}

void AppFileManager::saveSnapshot(App &app, const QString &path, const AppFileSnapshot &snapshot)
{
    // Another publisher's file
    if (isAppMismatched(app, fileAnswer(snapshot, path, app)))
        return;

    app.fileSnapshot = snapshot;

    if (!confAppManager()->updateAppFileSnapshot(app, FileUtil::normalizePath(path))) {
        qCWarning(LC) << "Snapshot update error:" << path;
    }
}

void AppFileManager::startWaiting(AppFileProc &proc)
{
    proc.deadline = m_clock.elapsed() + m_checkTimeoutMsecs;

    if (!m_timeoutTimer.isActive()) {
        m_timeoutTimer.start(m_checkTimeoutMsecs);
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

    App app = procApp(proc);

    takeProcSnapshot(app, proc);

    checkProc(pid, proc, app);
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
    const FORT_APP_FILE answer = fileAnswer(proc.file, proc.path, app);

    alertProcApp(proc, app, answer);

    proc.state = AppFileProc::StateChecked;

    setProcAnswer(pid, proc, answer);
}

// The answer doesn't confirm the path's Program, as the driver's fort_conf_app_file_check()
bool AppFileManager::isAppMismatched(const App &app, FORT_APP_FILE answer) const
{
    if (answer.unverified) {
        return app.hasFileChecks(m_fileChangeAskMode);
    }

    if (app.publisherId != 0 && app.publisherId != answer.publisher_id)
        return true;

    return answer.changed && app.hasSnapshotCheck(m_fileChangeAskMode);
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

    alertProcApp(proc, procApp(proc), unverifiedFile);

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
