#ifndef STATMANAGER_H
#define STATMANAGER_H

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>

#include <optional>

#include <sqlite/sqliteutilbase.h>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "statapp.h"
#include "trafbytes.h"

class LogEntryProcNew;
class LogEntryStatTraf;

class StatManager : public QObject, public IocService, public SqliteUtilBase
{
    Q_OBJECT

public:
    // The process's data by its Process New entry
    struct LoggedProcess
    {
        quint32 confAppId = 0; // of the program by the process's own path

        QString path;
        QString kernelPath;
        QString inheritKernelPath;
    };

    explicit StatManager(const QString &filePath, QObject *parent = nullptr, quint32 openFlags = 0);
    CLASS_DELETE_COPY_MOVE(StatManager)

    virtual void setActive(bool active);

    SqliteDb *sqliteDb() const { return m_sqliteDb.data(); }

    void setUp() override;

    bool logProcNew(const LogEntryProcNew &entry, qint64 unixTime = 0);
    bool logStatTraf(const LogEntryStatTraf &entry, qint64 unixTime = 0);

    // Writes the pending traffic to the DB: call it before reading the traffic from the DB
    bool flushTraffic();

    // By the user's request: a client waits for the service's write
    virtual bool flushMasterTraffic();

    std::optional<LoggedProcess> loggedProcess(quint32 pid) const;

    virtual bool deleteStatApp(const StatApp &app);

    virtual bool resetAppTrafTotals();

    // The app's id by its path, -1 if not found
    qint64 getAppId(const QString &appPath);

    qint32 getTrafficTime(const char *sql, const StatApp &app = {});

    TrafBytes getTraffic(const char *sql, qint32 trafTime, const StatApp &app = {});

    // The periods of the [fromTime, toTime] range having traffic, from the latest one
    QVector<TrafTimeBytes> getTrafficRange(
            const char *sql, qint32 fromTime, qint32 toTime, const StatApp &app = {});

    // The traffic of the current day and month, with the pending one
    TrafBytes getTrafficDay();
    TrafBytes getTrafficMonth();

    // Whether the time is in the statistics' Active Period
    bool isActivePeriod() const;

    bool exportBackup(const QString &path);
    virtual bool exportMasterBackup(const QString &path);

    // Removes the statistics of an earlier export
    bool removeBackup(const QString &path);

    bool importBackup(const QString &path);
    virtual bool importMasterBackup(const QString &path);

signals:
    void dayChanged(); // by the first traffic of the day

    void trafficCleared();

    void appStatRemoved(qint64 appId);
    void appCreated(qint64 appId, const QString &appPath);
    void appUpdated(qint64 appId); // it belongs to another program
    void trafficAdded(qint64 unixTime, quint64 inBytes, quint64 outBytes);

    void appTrafTotalsResetted();

public slots:
    virtual bool clearTraffic();

private:
    struct TrafLog;

    // The traffic not written to the DB yet: of the current hour, after a failed write of the
    // previous ones too
    struct PendingTraf
    {
        QHash<qint64, TrafBytes> apps; // appId => bytes
        TrafBytes sum;
    };

    bool setupDb();

    void setupTrafDate();

    void clearQuotas(bool isNewDay, bool isNewMonth);
    void checkQuotas(quint64 inBytes);

    bool updateTrafDay(qint64 unixTime);

    void logClear();

    void addLoggedProcess(const QString &appPath, quint32 confAppId, const LogEntryProcNew &entry);
    void removeLoggedProcess(quint32 pid);

    void addCachedAppId(const QString &appPath, qint64 appId);
    qint64 getCachedAppId(const QString &appPath) const;
    void removeCachedAppId(const QString &appPath);
    void clearAppIdCache();

    qint64 createAppId(const QString &appPath, quint32 confAppId, qint64 unixTime);
    qint64 getOrCreateAppId(const QString &appPath, quint32 confAppId, qint64 unixTime = 0);
    qint64 getOrCreateCachedAppId(const QString &appPath, quint32 confAppId, qint64 unixTime = 0);
    QVector<qint64> statAppIds(const StatApp &app);
    void updateConfAppId(qint64 appId, quint32 confAppId);
    bool deleteAppId(qint64 appId);

    void deleteOldTraffic(qint32 trafHour);

    void logTrafBytes(TrafLog &log, quint32 pid, const TrafBytes &bytes);
    void logProcessTrafBytes(TrafLog &log, const LoggedProcess &process, const TrafBytes &bytes);

    void addPendingTraffic(qint64 appId, const TrafBytes &bytes);
    void clearPendingTraffic();
    bool writePendingTraffic();
    bool doWritePendingTraffic();

    bool addTrafficList(const SqliteStmtList &stmts, const TrafBytes &bytes, qint64 appId = 0);

    bool addTraffic(SqliteStmt *stmt, const TrafBytes &bytes, qint64 appId = 0);

    // Without the flush: the graph's popup reads it by each traffic
    TrafBytes getTrafficWithPending(const char *sql, qint32 trafTime, qint32 pendingTrafTime);

    SqliteStmt *getStmt(const char *sql);
    SqliteStmt *getTrafficStmt(const char *sql, qint32 trafTime);
    SqliteStmt *getIdStmt(const char *sql, qint64 id);

private:
    bool m_active : 1 = false;

    qint32 m_trafHour = 0;
    qint32 m_trafDay = 0;
    qint32 m_trafMonth = 0;

    SqliteDbPtr m_sqliteDb;

    QHash<quint32, LoggedProcess> m_loggedProcessMap; // pid => process
    QHash<QString, qint64> m_appPathIdCache; // appPath => appId

    PendingTraf m_pendingTraf;

    TriggerTimer m_trafFlushTimer;
};

#endif // STATMANAGER_H
