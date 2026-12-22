#ifndef ACTIVITYMANAGER_H
#define ACTIVITYMANAGER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

#include <sqlite/sqlite_types.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqliteutilbase.h>

#include <activity/activity_types.h>
#include <activity/activitylistens.h>
#include <util/classhelpers.h>
#include <util/expiringhash.h>
#include <util/ioc/iocservice.h>
#include <util/net/processipkey.h>
#include <util/net/tcplistener.h>

class LogEntryConn;
class LogEntryFlowClosed;
class LogEntryFlowTraf;
class LogEntryProcExit;
class LogEntryProcNew;
class LogEntryProcStart;
class LogEntryStatTraf;

// The live processes with their allowed flows and listening TCP sockets, for the Activity window:
// the master keeps them in the DB (the `proc`, `flow` and `listen` tables), a client opens it
// read-only
class ActivityManager : public QObject, public IocService, public SqliteUtilBase
{
    Q_OBJECT

public:
    explicit ActivityManager(const QString &filePath, QObject *parent = nullptr,
            quint32 openFlags = SqliteDb::OpenDefaultReadWrite);
    CLASS_DELETE_COPY_MOVE(ActivityManager)

    SqliteDb *sqliteDb() const override { return m_sqliteDb.data(); }

    void setUp() override;

    void logConn(const LogEntryConn &entry);
    void logProcNew(const LogEntryProcNew &entry, const QString &path);
    void logProcStart(const LogEntryProcStart &entry);
    void logProcExit(const LogEntryProcExit &entry);
    void logFlowTraf(const LogEntryFlowTraf &entry);
    void logFlowClosed(const LogEntryFlowClosed &entry);
    void logStatTraf(const LogEntryStatTraf &entry);
    void logTime();

    // The polled listening sockets: their changes are committed at once
    void updateListens(const QList<TcpListener> &listeners);

    // The processed log buffer's changes, false when lost by a failed commit
    bool commitChanges();

    // The host name resolved after the flows' CONN
    void updateConnHost(const ProcessIpKey &key, const QString &name);

    // The flows aren't logged: the service starts with the old file left opened by a client
    void clear();

    // The live services' processes' command lines by their PIDs
    QHash<quint32, QString> serviceCommandLines() const;

    // The Programs with the highest speeds, the fastest first
    QList<ActivityAppSpeed> topApps(int limit) const;

signals:
    // The changes are committed: each log buffer and each late host name at most
    void activityChanged();

private:
    void restoreFlowHosts();
    bool setupDb();

    void startListensPolling();
    void pollListens();

    bool beginChanges();
    void rollbackChanges();
    void resetChanges();
    bool doneChange(SqliteStmt *stmt);
    bool doneChange(const char *sql, const QVariantList &vars);

    bool insertFlow(const LogEntryConn &entry);
    void upsertConnProc(const LogEntryConn &entry);
    void waitConnHost(const LogEntryConn &entry);
    void updateFlowReason(const LogEntryConn &entry);

    void updateFlowsTraf(const LogEntryFlowTraf &entry);

    bool deleteById(const char *sql, quint64 id);

    bool insertListens(const QList<ActivityListen> &newListens);
    void insertListenProc(quint32 pid);
    bool deleteListens(const QList<quint64> &listenIds);
    void removeProcListens(quint32 pid);

    void updateFlowsHost(const ProcessIpKey &key, const QString &name);

    void clearIdleSpeeds();

private:
    bool m_inChanges = false; // the write transaction is opened, till the log buffer's end
    bool m_changed = false; // the opened transaction has changes
    bool m_hasSpeeds = false; // the flows may have the speeds of the previous tick
    bool m_tickHasSpeeds = false; // the current tick's portions have set the speeds

    qint64 m_tick = 0; // the driver's log timer ticks, by the TIMEs

    SqliteDbPtr m_sqliteDb;

    QTimer m_listensTimer;

    ExpiringHash<ProcessIpKey, bool> m_hostWaits; // the flows logged without the host name

    ActivityListens m_listens;
};

#endif // ACTIVITYMANAGER_H
