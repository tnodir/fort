#ifndef APPFILEMANAGER_H
#define APPFILEMANAGER_H

#include <QElapsedTimer>
#include <QHash>
#include <QMultiHash>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <common/fortconf.h>

#include <conf/app.h>
#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "appinfo.h"

class LogEntryProcExit;
class LogEntryProcSign;
class LogEntryProcStart;

/* A process's file, checked for the driver */
struct AppFileProc
{
    enum State : qint8 {
        StateWaiting = 0, // for the file's info
        StateUnverified, // the file can't be identified
        StateChecked,
    };

    bool isWaitingAnswer() const { return state == StateWaiting && !answered; }

    bool alerted : 1 = false; // the answer doesn't confirm its Program
    bool answered : 1 = false;
    bool confirmed : 1 = false; // the file confirmed its Program before an update
    bool inherited : 1 = false; // the Program is found by the process's inherited name
    bool lookedUpAgain : 1 = false; // on the file's identity mismatch
    bool unread : 1 = false; // the file can't be read: answered by its Program
    bool unhashedTaken : 1 = false; // without a snapshot to compare with

    State state = StateWaiting;

    FORT_APP_FILE answer {};

    quint32 appId = 0; // the Program the driver found, which the file is checked for; 0 - none

    qint64 createTime = 0;
    qint64 deadline = 0; // of the waiting for the file's info

    AppFileKey fileKey; // the process's file's identity by the driver, file ID 0 - unknown

    QString path;

    AppFileSnapshot file; // the checked one
};

class AppFileManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit AppFileManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(AppFileManager)

    IniOptions::FileChangeAskMode fileChangeAskMode() const { return m_fileChangeAskMode; }

    void setCheckTimeout(int msecs) { m_checkTimeoutMsecs = msecs; }

    void setUp() override;
    void tearDown() override;

    App checkedApp(quint32 appId, const QString &path, bool inherited) const;

    FORT_APP_FILE fileAnswer(
            const AppFileSnapshot &file, const QString &path, const App &app) const;
    static FORT_APP_FILE unreadFileAnswer(const App &app);

    void logProcStart(const LogEntryProcStart &entry);
    void logProcSign(const LogEntryProcSign &entry);
    void logProcExit(const LogEntryProcExit &entry);

private slots:
    void handleFinishedInfoLookup(const QString &appPath, const AppInfo &appInfo);
    void handleAppsUpdated(const QVector<qint64> &appIdList);
    void handleConfChanged();
    void resetCheckFileAppPaths();
    void setupByConfIni();

    void checkTimeouts();
    void recheckProcs();
    void sendAnswers();

private:
    static quint16 filePublisherId(const AppFileSnapshot &file);

    App foundApp(quint32 appId) const;
    App pathApp(App app, const QString &path) const;
    App procApp(const AppFileProc &proc) const;

    bool isFileChanged(const AppFileSnapshot &file, const QString &path, const App &app) const;

    void recheckProc(quint32 pid, AppFileProc &proc, const App &foundApp, bool appUpdated);
    void removeProc(quint32 pid);

    void lookupFile(const QString &path);

    void takeAppPathFirstSnapshot(const QString &appPath, const AppInfo &appInfo);
    void takeFirstSnapshot(App &app, const QString &path, const AppFileSnapshot &file);
    void addPublisherApp(App &app, AppFileProc &proc);
    void takeProcSnapshot(App &app, const AppFileProc &proc);
    void takeAcceptedFiles(const QSet<qint64> &appIds);
    bool isProcFileAccepted(const AppFileProc &proc) const;
    void saveSnapshot(App &app, const QString &path, const AppFileSnapshot &snapshot);
    void writeSnapshot(App &app, const QString &path, const AppFileSnapshot &snapshot);

    void startWaiting(AppFileProc &proc);

    void checkProcFile(quint32 pid, AppFileProc &proc, const AppInfo &appInfo);
    void takeProcFile(quint32 pid, AppFileProc &proc, const AppInfo &appInfo);
    static void skipLaterSnapshot(App &app, AppFileProc &proc);
    static bool isProcFileUpdated(const AppFileProc &proc, const App &app);
    void checkProc(quint32 pid, AppFileProc &proc, App &app);
    bool isAppMismatched(const App &app, FORT_APP_FILE answer) const;
    bool isAlertedAgain(const AppFileProc &proc, const App &app) const;
    bool isPathFileAccepted(const QString &path, const App &app) const;
    void alertProcApp(AppFileProc &proc, const App &app, FORT_APP_FILE answer);

    void setProcUnverified(quint32 pid, AppFileProc &proc);
    void setProcAnswer(quint32 pid, AppFileProc &proc, FORT_APP_FILE answer);

    const QHash<QString, bool> &checkFileAppPaths();

private:
    bool m_checkFileAppPathsLoaded = false;
    bool m_recheckAll = false; // else the updated Programs' processes only
    IniOptions::FileChangeAskMode m_fileChangeAskMode = IniOptions::FileChangeAskNever;

    int m_checkTimeoutMsecs = 0;

    TriggerTimer m_recheckTimer;
    TriggerTimer m_sendTimer;
    TriggerTimer m_sendRetryTimer; // after a driver's error
    TriggerTimer m_purgeTimer; // of the deleted files' snapshots
    QTimer m_timeoutTimer;
    QElapsedTimer m_clock;

    QSet<quint32> m_sendPids;
    QSet<qint64> m_updatedAppIds; // till the recheck
    QSet<QString> m_lookupPaths;
    QHash<QString, bool> m_checkFileAppPaths; // path -> has a snapshot

    QHash<quint32, AppFileProc> m_procs;
    QMultiHash<QString, quint32> m_pathPids;
};

#endif // APPFILEMANAGER_H
