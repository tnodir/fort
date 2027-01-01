#include "appfilemanager.h"

#include <QLoggingCategory>

#include <utility>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confpublishermanager.h>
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
#include "appinfoutil.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("appInfo.appFile");

// The connections wait for the file's check, then go on as by an unverified file till it ends.
// A big file is hashed for seconds, one worker checks the files in turn: the limit is of a hung one
inline constexpr int FILE_CHECK_TIMEOUT_MSECS = 60000;

// The connections wait for the answers not taken by the driver
inline constexpr int SEND_RETRY_TIMEOUT_MSECS = 1000;

// The masks' files' snapshots are purged after new ones are taken
inline constexpr int PURGE_FILES_TIMEOUT_MSECS = 10 * 60 * 1000; // 10 minutes

// The file can't be identified: its Program doesn't match it, if the Program checks it
inline constexpr FORT_APP_FILE unverifiedFile = { .unverified = 1 };

bool isSameAnswer(FORT_APP_FILE a, FORT_APP_FILE b)
{
    return a.changed == b.changed && a.unverified == b.unverified && a.untrusted == b.untrusted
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

// Without the process's file ID, the path's current file is taken. The process's image file can't
// be written while it runs: a later USN is of its metadata, an earlier one is of the info read
// before the process's file (a deduped lookup).
bool isFileKeyMatched(const AppFileKey &procKey, const AppFileKey &fileKey)
{
    if (procKey.fileId == 0)
        return true;

    if (!procKey.isSameFile(fileKey))
        return false;

    return !fileKey.hasUsn() || procKey.usn <= fileKey.usn;
}

// After a failed signature's check the signer isn't known, while it decides: the unknown path's
// file may be of a trusted publisher, the Program's changed one may be the same publisher's update
bool isFileSignerMissed(const AppFileSnapshot &file, const App &app, bool changed)
{
    if (file.signStatus != AppInfo::SignError)
        return false;

    return changed || !(app.isValid() && app.publisherId == 0);
}

// The process's file can be accepted by the user: it's read and its signature is checked
bool isProcFileAcceptable(const AppFileProc &proc)
{
    return !proc.unread && proc.file.signStatus != AppInfo::SignError;
}

IniOptions::FileChangeAskMode iniFileChangeAskMode()
{
    return IniOptions::FileChangeAskMode(ini().fileChangeAskMode());
}

}

AppFileManager::AppFileManager(QObject *parent) :
    QObject(parent),
    m_checkTimeoutMsecs(FILE_CHECK_TIMEOUT_MSECS),
    m_sendTimer(/*interval=*/0),
    m_sendRetryTimer(SEND_RETRY_TIMEOUT_MSECS),
    m_purgeTimer(PURGE_FILES_TIMEOUT_MSECS)
{
    m_clock.start();

    m_timeoutTimer.setSingleShot(true);

    connect(&m_recheckTimer, &QTimer::timeout, this, &AppFileManager::recheckProcs);
    connect(&m_sendTimer, &QTimer::timeout, this, &AppFileManager::sendAnswers);
    connect(&m_sendRetryTimer, &QTimer::timeout, this, &AppFileManager::sendAnswers);
    connect(&m_purgeTimer, &QTimer::timeout, this, [] { confAppManager()->purgeAppFiles(); });
    connect(&m_timeoutTimer, &QTimer::timeout, this, &AppFileManager::checkTimeouts);
}

// The Program the driver found by its id (0 - none), with its snapshot of the path's file, as the
// driver checks the file
App AppFileManager::checkedApp(quint32 appId, const QString &path, bool inherited) const
{
    return procCheckedApp(pathApp(foundApp(appId), path), inherited);
}

// The answer to the driver for the path's file and the Program the driver found for it.
// Without a snapshot the file is taken as the first one.
FORT_APP_FILE AppFileManager::fileAnswer(
        const AppFileSnapshot &file, const QString &path, const App &app) const
{
    const bool changed = confAppManager()->isAppFileChanged(app, path, file, m_fileChangeAskMode);

    if (isFileSignerMissed(file, app, changed))
        return unverifiedFile;

    return {
        .changed = changed,
        .untrusted = Publisher::isExcludedFile(path),
        .publisher_id = confPublisherManager()->filePublisherId(file),
    };
}

// The answer for the path's file which can't be read. A mask without a publisher takes it as the
// first one, while there is no snapshot to compare it with.
FORT_APP_FILE AppFileManager::unreadFileAnswer(const App &app)
{
    if (!app.isWildcard || app.publisherId != 0)
        return unverifiedFile;

    return app.fileSnapshot.isEmpty() ? FORT_APP_FILE {} : unverifiedFile;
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
    return checkedApp(proc.appId, proc.path, proc.inherited);
}

void AppFileManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confAppManager = Fort::dependency<ConfAppManager>();
    auto confPublisherManager = Fort::dependency<ConfPublisherManager>();
    auto appInfoManager = Fort::dependency<AppInfoManager>();

    connect(appInfoManager, &AppInfoManager::lookupInfoUrgentFinished, this,
            &AppFileManager::handleFinishedInfoLookup);

    connect(confAppManager, &ConfAppManager::appsChanged, this,
            &AppFileManager::resetNoSnapshotAppPaths);
    connect(confAppManager, &ConfAppManager::appsDriverUpdated, this,
            &AppFileManager::handleAppsUpdated);
    connect(confAppManager, &ConfAppManager::appDeleted, this,
            [&](qint64 appId) { handleAppsUpdated({ appId }); });
    connect(confPublisherManager, &ConfPublisherManager::publishersChanged, this,
            &AppFileManager::handleConfChanged);
    connect(confManager, &ConfManager::imported, this, &AppFileManager::handleConfChanged);

    m_fileChangeAskMode = iniFileChangeAskMode();

    connect(confManager, &ConfManager::iniChanged, this, &AppFileManager::setupByConfIni);
}

void AppFileManager::tearDown()
{
    confManager()->disconnect(this);
    appInfoManager()->disconnect(this);
    confAppManager()->disconnect(this);
    confPublisherManager()->disconnect(this);
}

void AppFileManager::logProcStart(const LogEntryProcStart &entry)
{
    const auto &appPaths = noSnapshotAppPaths();
    if (appPaths.isEmpty())
        return;

    const QString path = entry.path();

    // Take the first snapshot: the driver requests the check of a file with a snapshot itself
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
    proc.path = entry.path();

    // A service's file is its DLL, the process's one is svchost.exe
    if (FileUtil::isAppFile(proc.path)) {
        proc.fileKey = {
            .volumeSerial = entry.volumeSerial(),
            .usn = entry.usn(),
            .fileId = entry.fileId(),
        };
    }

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

void AppFileManager::handleAppsUpdated(const QVector<qint64> &appIdList)
{
    for (const qint64 appId : appIdList) {
        m_updatedAppIds.insert(appId);
    }

    resetNoSnapshotAppPaths();

    m_recheckTimer.startTrigger();
}

void AppFileManager::handleConfChanged()
{
    m_recheckAll = true;

    resetNoSnapshotAppPaths();

    m_recheckTimer.startTrigger();
}

void AppFileManager::resetNoSnapshotAppPaths()
{
    m_noSnapshotAppPathsLoaded = false;
}

void AppFileManager::setupByConfIni()
{
    const auto askMode = iniFileChangeAskMode();
    if (m_fileChangeAskMode == askMode)
        return;

    m_fileChangeAskMode = askMode;

    // The Programs' snapshot checks are off by the "Never" mode
    confAppManager()->updateDriverConf();

    handleConfChanged();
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
    const bool recheckAll = std::exchange(m_recheckAll, false);
    const QSet<qint64> updatedAppIds = std::exchange(m_updatedAppIds, {});

    takeAcceptedFiles(updatedAppIds);

    QHash<quint32, App> apps; // by the processes' Programs

    for (auto it = m_procs.begin(); it != m_procs.end(); ++it) {
        AppFileProc &proc = it.value();
        if (proc.state != AppFileProc::StateChecked)
            continue;

        const bool appUpdated = updatedAppIds.contains(proc.appId);
        if (!recheckAll && !appUpdated)
            continue;

        auto appIt = apps.find(proc.appId);
        if (appIt == apps.end()) {
            appIt = apps.insert(proc.appId, foundApp(proc.appId));
        }

        recheckProc(it.key(), proc, appIt.value(), appUpdated);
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

    if (procs.isEmpty())
        return;

    ConfBuffer confBuf;
    confBuf.writeProcPublishers(procs);

    auto driverManager = Fort::driverManager();

    if (!driverManager->writePending(confBuf.buffer(), DriverCommon::ioctlSetProcPublisher())) {
        qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();

        m_sendRetryTimer.startTrigger();
        return;
    }

    m_sendPids.clear();
}

void AppFileManager::recheckProc(
        quint32 pid, AppFileProc &proc, const App &foundApp, bool appUpdated)
{
    App app = procCheckedApp(pathApp(foundApp, proc.path), proc.inherited);

    if (appUpdated && isAlertedAgain(proc, app)) {
        proc.alerted = false;
    }

    checkProc(pid, proc, app);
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
    if (!noSnapshotAppPaths().contains(path))
        return;

    App app = confAppManager()->appByPath(path);
    if (!app.isValid())
        return;

    takeFirstSnapshot(app, path, appInfo.fileSnapshot());
}

// Trust on first use: the checked file of a Program without its snapshot
void AppFileManager::takeFirstSnapshot(App &app, const QString &path, const AppFileSnapshot &file)
{
    if (!file.isVerified())
        return; // The next check takes it

    saveSnapshot(app, path, file);
}

// The unknown program allowed by its file's trusted publisher is added to the Programs: the driver
// is answered for the added one
void AppFileManager::addPublisherApp(App &app, AppFileProc &proc)
{
    if (proc.appId != 0 || proc.inherited)
        return;

    const bool isExcluded = Publisher::isExcludedFile(proc.path);
    const quint16 publisherId =
            !isExcluded ? confPublisherManager()->filePublisherId(proc.file) : 0;
    if (publisherId == 0)
        return;

    const App publisherApp = confPublisherManager()->addPublisherApp(proc.path, publisherId);
    if (!publisherApp.isValid())
        return;

    app = publisherApp;
    proc.appId = quint32(app.appId);
}

// The process's checked file as its Program's snapshot: a mask's new file, the same publisher's
// update or the signer of the same file found later; not on a recheck: a running process may be of
// the former file
void AppFileManager::takeProcSnapshot(App &app, const AppFileProc &proc)
{
    if (!app.hasSnapshotCheck(m_fileChangeAskMode))
        return;

    if (app.fileSnapshot.isEmpty()) {
        takeFirstSnapshot(app, proc.path, proc.file);
    } else if (proc.file.isUpdate(app.fileSnapshot)) {
        saveSnapshot(app, proc.path, app.fileSnapshot.updatedBy(proc.file));
    } else if (proc.file.isSignedLater(app.fileSnapshot)) {
        saveSnapshot(app, proc.path, app.fileSnapshot.signedBy(proc.file));
    }
}

// The user accepted all the mask's files' changes: the running processes' files are taken together,
// else the one taken first may be of a higher version than the other ones
void AppFileManager::takeAcceptedFiles(const QSet<qint64> &appIds)
{
    QVector<AppFileProc> procs;

    for (const AppFileProc &proc : std::as_const(m_procs)) {
        if (appIds.contains(proc.appId) && isProcFileAccepted(proc)) {
            procs.append(proc);
        }
    }

    for (const AppFileProc &proc : std::as_const(procs)) {
        App app = procApp(proc);
        writeSnapshot(app, proc.path, proc.file);
    }
}

// The alerted process's file has nothing to be compared with now
bool AppFileManager::isProcFileAccepted(const AppFileProc &proc) const
{
    if (!proc.alerted || !proc.file.isVerified())
        return false;

    const App app = procApp(proc);
    if (!app.isWildcard || !app.fileSnapshot.isEmpty())
        return false;

    if (!app.hasSnapshotCheck(m_fileChangeAskMode))
        return false;

    if (confAppManager()->isAppFileChanged(app, proc.path, proc.file, m_fileChangeAskMode))
        return false;

    // Not of the path's former file
    AppInfo appInfo;
    return appInfoManager()->loadFreshInfoFromDb(proc.path, appInfo)
            && appInfo.fileHash == proc.file.hash;
}

void AppFileManager::saveSnapshot(App &app, const QString &path, const AppFileSnapshot &snapshot)
{
    // Another publisher's file or a mask's older one
    if (isAppMismatched(app, fileAnswer(snapshot, path, app)))
        return;

    writeSnapshot(app, path, snapshot);
}

void AppFileManager::writeSnapshot(App &app, const QString &path, const AppFileSnapshot &snapshot)
{
    app.fileSnapshot = snapshot;

    if (!confAppManager()->updateAppFileSnapshot(app, FileUtil::normalizePath(path))) {
        qCWarning(LC) << "Snapshot update error:" << path;
    }

    if (app.isWildcard) {
        m_purgeTimer.startTrigger();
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
    const bool fileRead = appInfo.isFileRead();
    const bool fileMatched = fileRead && isFileKeyMatched(proc.fileKey, appInfo.fileKey);

    // The info may be of the path's former file: look up its current one
    if (!fileMatched && !proc.lookedUpAgain) {
        proc.lookedUpAgain = true;
        lookupFile(proc.path);
        return;
    }

    // The path's file isn't the process's one
    if (fileRead && !fileMatched) {
        setProcUnverified(pid, proc);
        return;
    }

    takeProcFile(pid, proc, appInfo);
}

void AppFileManager::takeProcFile(quint32 pid, AppFileProc &proc, const AppInfo &appInfo)
{
    proc.unread = !appInfo.isFileRead();
    proc.file = appInfo.fileSnapshot();

    App app = procApp(proc);

    addPublisherApp(app, proc);

    takeProcSnapshot(app, proc);

    checkProc(pid, proc, app);
}

// The file without a hash, checked while there was no snapshot of the path, isn't compared with a
// later one
void AppFileManager::skipLaterSnapshot(App &app, AppFileProc &proc)
{
    if (!proc.file.hash.isEmpty())
        return;

    if (app.fileSnapshot.isEmpty()) {
        proc.unhashedTaken = true;
    } else if (proc.unhashedTaken) {
        app.fileSnapshot = {};
    }
}

// The still running process of a file replaced by the same publisher's update later. A new process
// of the replaced file is a downgrade.
bool AppFileManager::isProcFileUpdated(const AppFileProc &proc, const App &app)
{
    if (!proc.confirmed)
        return false;

    // Without the path's snapshot a higher version is of another path
    return app.fileSnapshot.isEmpty() || app.fileSnapshot.isUpdate(proc.file);
}

void AppFileManager::checkProc(quint32 pid, AppFileProc &proc, App &app)
{
    skipLaterSnapshot(app, proc);

    FORT_APP_FILE answer =
            proc.unread ? unreadFileAnswer(app) : fileAnswer(proc.file, proc.path, app);

    if (isProcFileUpdated(proc, app)) {
        answer.changed = false;
    }

    const bool wasConfirmed = proc.confirmed;

    if (!answer.changed && !answer.unverified) {
        proc.confirmed = true;
    }

    alertProcApp(proc, app, answer);

    if (proc.confirmed && !wasConfirmed) {
        recheckAlertedFiles(proc, app);
    }

    proc.state = AppFileProc::StateChecked;

    setProcAnswer(pid, proc, answer);
}

// The answer doesn't confirm the path's Program, as the driver decides by its conf
bool AppFileManager::isAppMismatched(const App &app, FORT_APP_FILE answer) const
{
    FORT_APP_DATA appData = {};
    appData.flags.found = app.isValid();
    appData.flags.check_file = app.hasSnapshotCheck(m_fileChangeAskMode);
    appData.publisher_id = app.publisherId;

    return DriverCommon::confAppFileMismatch(appData, answer);
}

// The Program's update (e.g. its Allow) deletes the alert, but doesn't accept the file: the
// Program not blocked by the user is alerted again. A file not read or with a failed signature's
// check can't be accepted.
bool AppFileManager::isAlertedAgain(const AppFileProc &proc, const App &app) const
{
    if (!proc.alerted || !isProcFileAcceptable(proc))
        return false;

    return !app.blocked && !isPathFileAccepted(proc.path, app);
}

// Nothing to accept: the path's current file is deleted or confirms the Program
bool AppFileManager::isPathFileAccepted(const QString &path, const App &app) const
{
    if (!AppInfoUtil::fileExists(path))
        return true;

    AppInfo appInfo;
    if (!appInfoManager()->loadFreshInfoFromDb(path, appInfo) || !appInfo.isSignChecked())
        return false;

    return !isAppMismatched(app, fileAnswer(appInfo.fileSnapshot(), path, app));
}

// The process's mismatch is alerted once, till its file confirms the Program
void AppFileManager::alertProcApp(AppFileProc &proc, const App &app, FORT_APP_FILE answer)
{
    const bool mismatched = isAppMismatched(app, answer);

    // The trusted publisher's file not verified isn't another publisher's one: it's only logged
    const bool isAlerted = mismatched && !(app.trustPublisher && answer.unverified);

    if (isAlerted && !proc.alerted) {
        const QString normPath = FileUtil::normalizePath(proc.path);

        resetAcceptedAlertFile(app.appId, normPath);

        confAppManager()->addAlertedApp(app.appId, normPath);
    }

    proc.alerted = isAlerted;
}

// The alert's file with nothing to accept now gives its place to the path's one
void AppFileManager::resetAcceptedAlertFile(quint32 appId, const QString &normPath)
{
    // As it's now, with its checks: the process's one may be loaded before another process's alert
    // or not check the file of an inherited name
    const App app = foundApp(appId);

    const QString &alertPath = app.alertFilePath;
    if (alertPath.isEmpty() || alertPath == normPath)
        return;

    if (isPathFileAccepted(alertPath, pathApp(app, alertPath))) {
        confAppManager()->resetAlertedAppFile(appId, alertPath);
    }
}

// The process's file is the alert's one and confirms the Program now: the running processes of the
// Program's other mismatched files are alerted again to take its place
void AppFileManager::recheckAlertedFiles(const AppFileProc &proc, const App &app)
{
    if (proc.alerted || app.alertFilePath != FileUtil::normalizePath(proc.path))
        return;

    m_updatedAppIds.insert(app.appId);
    m_recheckTimer.startTrigger();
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

// The exact paths of the Programs checking their files' changes, without a snapshot yet: none in
// the "never" mode
const QSet<QString> &AppFileManager::noSnapshotAppPaths()
{
    if (!m_noSnapshotAppPathsLoaded) {
        m_noSnapshotAppPathsLoaded = true;
        m_noSnapshotAppPaths = (m_fileChangeAskMode != IniOptions::FileChangeAskNever)
                ? confAppManager()->noSnapshotAppPaths()
                : QSet<QString>();
    }

    return m_noSnapshotAppPaths;
}
