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
    bool lookedUpAgain : 1 = false; // on the file's identity mismatch

    State state = StateWaiting;

    FORT_APP_FILE answer {};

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

    void setUp() override;
    void tearDown() override;

    void logProcStart(const LogEntryProcStart &entry);
    void logProcSign(const LogEntryProcSign &entry);
    void logProcExit(const LogEntryProcExit &entry);

private slots:
    void handleFinishedInfoLookup(const QString &appPath, const AppInfo &appInfo);
    void handleAppsChanged();
    void setupByConfIni();

    void checkTimeouts();
    void recheckProcs();
    void sendAnswers();

private:
    FORT_APP_FILE fileAnswer(const AppFileSnapshot &file, const App &app) const;

    void removeProc(quint32 pid);

    void lookupFile(const QString &path);

    void takeFirstSnapshot(const QString &appPath, const AppInfo &appInfo);

    void startWaiting(AppFileProc &proc);

    void checkProcFile(quint32 pid, AppFileProc &proc, const AppInfo &appInfo);
    void checkProcFileMismatch(quint32 pid, AppFileProc &proc);
    void checkProc(quint32 pid, AppFileProc &proc, const App &app);
    void alertProcApp(AppFileProc &proc, const App &app, FORT_APP_FILE answer);

    void setProcUnverified(quint32 pid, AppFileProc &proc);
    void setProcUnverifiedAnswer(quint32 pid, AppFileProc &proc);
    void setProcAnswer(quint32 pid, AppFileProc &proc, FORT_APP_FILE answer);

    const QHash<QString, bool> &checkFileAppPaths();

private:
    bool m_checkFileAppPathsLoaded = false;
    IniOptions::FileChangeAskMode m_fileChangeAskMode = IniOptions::FileChangeAskNever;

    TriggerTimer m_recheckTimer;
    TriggerTimer m_sendTimer;
    QTimer m_timeoutTimer;
    QElapsedTimer m_clock;

    QSet<quint32> m_sendPids;
    QSet<QString> m_lookupPaths;
    QHash<QString, bool> m_checkFileAppPaths; // path -> has a snapshot

    QHash<quint32, AppFileProc> m_procs;
    QMultiHash<QString, quint32> m_pathPids;
};

#endif // APPFILEMANAGER_H
