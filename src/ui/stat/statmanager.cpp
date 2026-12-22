#include "statmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbutil.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/firewallconf.h>
#include <driver/drivercommon.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <log/logentryprocnew.h>
#include <log/logentrystattraf.h>
#include <stat/quotamanager.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/osutil.h>

#include "statsql.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("stat");

inline constexpr int DATABASE_USER_VERSION = 10;

inline constexpr qint64 INVALID_APP_ID = Q_INT64_C(-1);

// Each write rewrites the DB's whole pages: the driver's traffic (2 times per second) is summed
inline constexpr int trafFlushMsecs = 10 * 1000;

bool migrateFunc(SqliteDb *db, int version, bool isNewDb, void *ctx)
{
    Q_UNUSED(ctx);

    if (isNewDb) {
        // COMPAT: DB schema
        return true;
    }

    // COMPAT: DB content
    if (version < 3) {
        // Move apps' total traffic to separate table
        const QString srcSchema = SqliteDb::migrationOldSchemaName();
        const QString dstSchema = SqliteDb::migrationNewSchemaName();

        const auto sql = QString("INSERT INTO %1 (%3) SELECT %3 FROM %2;")
                                 .arg(SqliteDb::entityName(dstSchema, "traffic_app"),
                                         SqliteDb::entityName(srcSchema, "app"),
                                         "app_id, traf_time, in_bytes, out_bytes");
        db->executeStr(sql);
    }

    return true;
}

SqliteDb::MigrateOptions migrateOptions()
{
    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/stat/migrations/traf",
        .version = DATABASE_USER_VERSION,
        .recreate = true,
        .migrateFunc = &migrateFunc,
        .ftsTables = {
            {
                .contentTable = "app",
                .contentRowid = "app_id",
                .columns = { "path", "name" },
            },
        },
    };

    return opt;
}

}

// The statements by the traffic periods: the n-th insert is for the n-th update
struct StatManager::TrafStmts
{
    SqliteStmtList insert;
    SqliteStmtList update;
};

// The state of logging a traffic entry's processes
struct StatManager::TrafLog
{
    bool logStat = false;
    qint64 unixTime = 0;
    TrafBytes sum;
};

StatManager::StatManager(const QString &filePath, QObject *parent, quint32 openFlags) :
    QObject(parent), m_sqliteDb(new SqliteDb(filePath, openFlags)), m_trafFlushTimer(trafFlushMsecs)
{
    connect(&m_trafFlushTimer, &QTimer::timeout, this, &StatManager::flushTraffic);
}

void StatManager::setActive(bool active)
{
    if (m_active == active)
        return;

    m_active = active;

    if (!m_active) {
        flushTraffic();
        logClear();
    }
}

void StatManager::setUp()
{
    setupDb();
}

void StatManager::setupTrafDate()
{
    m_trafHour = m_trafDay = m_trafMonth = 0;
}

bool StatManager::isActivePeriod() const
{
    const auto &conf = Fort::conf();

    return confTimePeriodManager()->isTimePeriodActive(
            conf.activePeriodEnabled(), conf.activePeriodId());
}

void StatManager::clearQuotas(bool isNewDay, bool isNewMonth)
{
    auto quotaManager = Fort::quotaManager();

    if (isNewDay && m_trafDay != 0) {
        quotaManager->clear(QuotaManager::AlertDay);
    }

    if (isNewMonth && m_trafMonth != 0) {
        quotaManager->clear(QuotaManager::AlertMonth);
    }
}

void StatManager::checkQuotas(quint64 inBytes)
{
    if (!isActivePeriod())
        return;

    auto quotaManager = Fort::quotaManager();

    // Update quota traffic bytes
    quotaManager->addTraf(inBytes);

    quotaManager->checkQuota(QuotaManager::AlertDay, m_trafDay);
    quotaManager->checkQuota(QuotaManager::AlertMonth, m_trafMonth);
}

bool StatManager::updateTrafDay(qint64 unixTime)
{
    const qint32 trafHour = DateUtil::getUnixHour(unixTime);
    const bool isNewHour = (trafHour != m_trafHour);

    // The pending traffic is of the previous hour
    if (isNewHour) {
        flushTraffic();
    }

    const qint32 trafDay = isNewHour ? DateUtil::getUnixDay(unixTime) : m_trafDay;
    const bool isNewDay = (trafDay != m_trafDay);

    const qint32 trafMonth =
            isNewDay ? DateUtil::getUnixMonth(unixTime, ini().monthStart()) : m_trafMonth;
    const bool isNewMonth = (trafMonth != m_trafMonth);

    // Initialize quotas traffic bytes
    clearQuotas(isNewDay, isNewMonth);

    m_trafHour = trafHour;
    m_trafDay = trafDay;
    m_trafMonth = trafMonth;

    return isNewDay;
}

bool StatManager::clearTraffic()
{
    bool ok;

    beginWriteTransaction();

    ok = sqliteDb()->execute(StatSql::sqlDeleteAllTraffic);

    endTransaction(ok);

    if (!ok)
        return false;

    sqliteDb()->vacuum(); // Vacuum outside of transaction

    clearPendingTraffic();
    clearAppIdCache();

    setupTrafDate();

    quotaManager()->clear();

    emit trafficCleared();

    return true;
}

bool StatManager::setupDb()
{
    SqliteDb::MigrateOptions opt = migrateOptions();

    return sqliteDb()->openAndMigrate(opt);
}

void StatManager::logClear()
{
    m_loggedProcessMap.clear();
}

void StatManager::addLoggedProcess(const QString &appPath, const LogEntryProcNew &entry)
{
    const quint32 pid = entry.pid();

    // The exited process's ID may be reused by a new process with another path
    m_loggedProcessMap.insert(pid,
            {
                    .path = appPath,
                    .kernelPath = entry.kernelPath(),
                    .inheritKernelPath = entry.inheritKernelPath(),
            });
}

void StatManager::removeLoggedProcess(quint32 pid)
{
    m_loggedProcessMap.remove(pid);
}

void StatManager::addCachedAppId(const QString &appPath, qint64 appId)
{
    m_appPathIdCache.insert(appPath, appId);
}

qint64 StatManager::getCachedAppId(const QString &appPath) const
{
    return m_appPathIdCache.value(appPath, INVALID_APP_ID);
}

void StatManager::removeCachedAppId(const QString &appPath)
{
    m_appPathIdCache.remove(appPath);
}

void StatManager::clearAppIdCache()
{
    m_appPathIdCache.clear();
}

bool StatManager::logProcNew(const LogEntryProcNew &entry, qint64 unixTime)
{
    const QString appPath = entry.path();

    addLoggedProcess(appPath, entry);

    return getOrCreateCachedAppId(appPath, entry.appId(), unixTime) != INVALID_APP_ID;
}

std::optional<StatManager::LoggedProcess> StatManager::loggedProcess(quint32 pid) const
{
    const auto it = m_loggedProcessMap.constFind(pid);
    if (it == m_loggedProcessMap.constEnd())
        return {};

    return *it;
}

bool StatManager::logStatTraf(const LogEntryStatTraf &entry, qint64 unixTime)
{
    const bool logStat = m_active && conf().logStat() && isActivePeriod();

    const bool isNewDay = updateTrafDay(unixTime);

    if (isNewDay) {
        deleteOldTraffic(m_trafHour);
    }

    // Sum traffic bytes
    TrafLog log = {
        .logStat = logStat,
        .unixTime = unixTime,
    };

    const int procCount = entry.procCount();

    for (int i = 0; i < procCount; ++i) {
        const LogEntryStatTraf::ProcTraf procTraf = entry.procTraf(i);

        logTrafBytes(log, procTraf.pid, { procTraf.inBytes, procTraf.outBytes });

        if (procTraf.inactive) {
            removeLoggedProcess(procTraf.pid);
        }
    }

    if (isNewDay) {
        emit dayChanged();
    }

    // Check quotas
    checkQuotas(log.sum.inBytes);

    // Notify about sum traffic bytes
    emit trafficAdded(unixTime, log.sum.inBytes, log.sum.outBytes);

    return true;
}

bool StatManager::flushTraffic()
{
    if (m_pendingTraf.sum.isEmpty())
        return true;

    if (!writePendingTraffic()) {
        m_trafFlushTimer.startTrigger(); // try again later
        return false;
    }

    clearPendingTraffic();

    return true;
}

bool StatManager::deleteStatApp(qint64 appId)
{
    m_pendingTraf.apps.remove(appId);

    beginWriteTransaction();

    DbUtil::doList({ getIdStmt(StatSql::sqlDeleteAppTrafHour, appId),
            getIdStmt(StatSql::sqlDeleteAppTrafDay, appId),
            getIdStmt(StatSql::sqlDeleteAppTrafMonth, appId),
            getIdStmt(StatSql::sqlDeleteAppTrafTotal, appId) });

    deleteAppId(appId);

    commitTransaction();

    emit appStatRemoved(appId);

    return true;
}

bool StatManager::resetAppTrafTotals()
{
    flushTraffic();

    SqliteStmt *stmt = getStmt(StatSql::sqlResetAppTrafTotals);
    const qint64 unixTime = DateUtil::getUnixTime();

    stmt->bindInt(1, DateUtil::getUnixHour(unixTime));

    const bool ok = sqliteDb()->done(stmt);

    if (ok) {
        emit appTrafTotalsResetted();
    }

    return ok;
}

qint64 StatManager::createAppId(const QString &appPath, quint32 confAppId, qint64 unixTime)
{
    const auto appName = appInfoCache()->appName(appPath);

    SqliteStmt *stmt = getStmt(StatSql::sqlInsertAppId);

    stmt->bindVar(1, DbVar::nullable(confAppId));
    stmt->bindText(2, appPath);
    stmt->bindText(3, appName);
    stmt->bindInt64(4, unixTime);

    if (sqliteDb()->done(stmt)) {
        return sqliteDb()->lastInsertRowid();
    }

    return INVALID_APP_ID;
}

qint64 StatManager::getOrCreateAppId(const QString &appPath, quint32 confAppId, qint64 unixTime)
{
    qint64 appId = getAppId(appPath);
    if (appId == INVALID_APP_ID) {
        if (unixTime == 0) {
            unixTime = DateUtil::getUnixTime();
        }
        appId = createAppId(appPath, confAppId, unixTime);

        if (appId != INVALID_APP_ID) {
            emit appCreated(appId, appPath);
        }
    }
    return appId;
}

qint64 StatManager::getOrCreateCachedAppId(
        const QString &appPath, quint32 confAppId, qint64 unixTime)
{
    qint64 appId = getCachedAppId(appPath);
    if (appId == INVALID_APP_ID) {
        appId = getOrCreateAppId(appPath, confAppId, unixTime);

        if (appId != INVALID_APP_ID) {
            addCachedAppId(appPath, appId);
        }
    }
    return appId;
}

bool StatManager::deleteAppId(qint64 appId)
{
    SqliteStmt *stmt = getIdStmt(StatSql::sqlDeleteAppId, appId);

    const auto stepRes = stmt->step();
    const bool ok = (stepRes != SqliteStmt::StepError && sqliteDb()->changes() != 0);

    if (ok) {
        const QString appPath = stmt->columnText(0);
        removeCachedAppId(appPath);
    }

    stmt->reset();

    return ok;
}

void StatManager::deleteOldTraffic(qint32 trafHour)
{
    beginWriteTransaction();

    SqliteStmtList deleteTrafStmts;

    // Traffic Hour
    const int trafHourKeepDays = ini().trafHourKeepDays();
    if (trafHourKeepDays >= 0) {
        const qint32 oldTrafHour = trafHour - 24 * trafHourKeepDays;

        deleteTrafStmts << getTrafficStmt(StatSql::sqlDeleteTrafAppHour, oldTrafHour)
                        << getTrafficStmt(StatSql::sqlDeleteTrafHour, oldTrafHour);
    }

    // Traffic Day
    const int trafDayKeepDays = ini().trafDayKeepDays();
    if (trafDayKeepDays >= 0) {
        const qint32 oldTrafDay = trafHour - 24 * trafDayKeepDays;

        deleteTrafStmts << getTrafficStmt(StatSql::sqlDeleteTrafAppDay, oldTrafDay)
                        << getTrafficStmt(StatSql::sqlDeleteTrafDay, oldTrafDay);
    }

    // Traffic Month
    const int trafMonthKeepMonths = ini().trafMonthKeepMonths();
    if (trafMonthKeepMonths >= 0) {
        const qint32 oldTrafMonth = DateUtil::addUnixMonths(trafHour, -trafMonthKeepMonths);

        deleteTrafStmts << getTrafficStmt(StatSql::sqlDeleteTrafAppMonth, oldTrafMonth)
                        << getTrafficStmt(StatSql::sqlDeleteTrafMonth, oldTrafMonth);
    }

    DbUtil::doList(deleteTrafStmts);

    commitTransaction();
}

void StatManager::logTrafBytes(TrafLog &log, quint32 pid, const TrafBytes &bytes)
{
    const auto process = loggedProcess(pid);

    if (Q_UNLIKELY(!process)) {
        qCCritical(LC) << "UI & Driver's states mismatch! Expected processes:"
                       << m_loggedProcessMap.keys() << "Got:" << pid;
        return;
    }

    if (bytes.isEmpty())
        return;

    logAppTrafBytes(log, process->path, bytes);

    // Update sum traffic bytes
    log.sum += bytes;
}

void StatManager::logAppTrafBytes(TrafLog &log, const QString &appPath, const TrafBytes &bytes)
{
    const qint64 appId = getOrCreateCachedAppId(appPath, /*confAppId=*/0, log.unixTime);

    // The DB is unavailable: the bytes are only summed for the quotas and the graph
    if (appId == INVALID_APP_ID)
        return;

    if (log.logStat) {
        addPendingTraffic(appId, bytes);
    }
}

void StatManager::addPendingTraffic(qint64 appId, const TrafBytes &bytes)
{
    m_pendingTraf.apps[appId] += bytes;
    m_pendingTraf.sum += bytes;

    m_trafFlushTimer.startTrigger();
}

void StatManager::clearPendingTraffic()
{
    m_trafFlushTimer.stop();

    m_pendingTraf = {};
}

bool StatManager::writePendingTraffic()
{
    return beginWriteTransaction() && doWritePendingTraffic() && commitTransaction();
}

bool StatManager::doWritePendingTraffic()
{
    const TrafStmts appStmts = {
        .insert = {
                getTrafficStmt(StatSql::sqlInsertTrafAppHour, m_trafHour),
                getTrafficStmt(StatSql::sqlInsertTrafAppDay, m_trafDay),
                getTrafficStmt(StatSql::sqlInsertTrafAppMonth, m_trafMonth),
                getTrafficStmt(StatSql::sqlInsertTrafAppTotal, m_trafHour),
        },
        .update = {
                getTrafficStmt(StatSql::sqlUpdateTrafAppHour, m_trafHour),
                getTrafficStmt(StatSql::sqlUpdateTrafAppDay, m_trafDay),
                getTrafficStmt(StatSql::sqlUpdateTrafAppMonth, m_trafMonth),
                getTrafficStmt(StatSql::sqlUpdateTrafAppTotal, -1),
        },
    };

    // Update or insert app bytes
    for (auto it = m_pendingTraf.apps.cbegin(); it != m_pendingTraf.apps.cend(); ++it) {
        if (!updateTrafficList(appStmts, it.value(), it.key()))
            return false;
    }

    const TrafStmts totalStmts = {
        .insert = {
                getTrafficStmt(StatSql::sqlInsertTrafHour, m_trafHour),
                getTrafficStmt(StatSql::sqlInsertTrafDay, m_trafDay),
                getTrafficStmt(StatSql::sqlInsertTrafMonth, m_trafMonth),
        },
        .update = {
                getTrafficStmt(StatSql::sqlUpdateTrafHour, m_trafHour),
                getTrafficStmt(StatSql::sqlUpdateTrafDay, m_trafDay),
                getTrafficStmt(StatSql::sqlUpdateTrafMonth, m_trafMonth),
        },
    };

    // Update or insert total bytes
    return updateTrafficList(totalStmts, m_pendingTraf.sum);
}

bool StatManager::updateTrafficList(const TrafStmts &stmts, const TrafBytes &bytes, qint64 appId)
{
    const int count = stmts.update.size();
    for (int i = 0; i < count; ++i) {
        if (updateTraffic(stmts.update.at(i), bytes, appId)
                || updateTraffic(stmts.insert.at(i), bytes, appId))
            continue;

        qCCritical(LC) << "Update traffic error:" << sqliteDb()->errorMessage()
                       << "inBytes:" << bytes.inBytes << "outBytes:" << bytes.outBytes
                       << "appId:" << appId << "index:" << i;

        // SQLite itself rolls the transaction back on some errors (e.g. a full disk):
        // the next statements would be written without it
        if (sqliteDb()->isAutoCommit())
            return false;
    }

    return true;
}

bool StatManager::updateTraffic(SqliteStmt *stmt, const TrafBytes &bytes, qint64 appId)
{
    stmt->bindInt64(2, bytes.inBytes);
    stmt->bindInt64(3, bytes.outBytes);

    if (appId != 0) {
        stmt->bindInt64(4, appId);
    }

    return sqliteDb()->done(stmt);
}

qint64 StatManager::getAppId(const QString &appPath)
{
    qint64 appId = INVALID_APP_ID;

    SqliteStmt *stmt = getStmt(StatSql::sqlSelectAppId);

    stmt->bindText(1, appPath);
    if (stmt->step() == SqliteStmt::StepRow) {
        appId = stmt->columnInt64();
    }
    stmt->reset();

    return appId;
}

qint32 StatManager::getTrafficTime(const char *sql, qint64 appId)
{
    qint32 trafTime = 0;

    SqliteStmt *stmt = getStmt(sql);

    if (appId != 0) {
        stmt->bindInt64(1, appId);
    }

    if (stmt->step() == SqliteStmt::StepRow) {
        trafTime = stmt->columnInt();
    }
    stmt->reset();

    return trafTime;
}

TrafBytes StatManager::getTraffic(const char *sql, qint32 trafTime, qint64 appId)
{
    TrafBytes bytes;

    SqliteStmt *stmt = getStmt(sql);

    stmt->bindInt(1, trafTime);

    if (appId != 0) {
        stmt->bindInt64(2, appId);
    }

    if (stmt->step() == SqliteStmt::StepRow) {
        bytes.inBytes = stmt->columnInt64(0);
        bytes.outBytes = stmt->columnInt64(1);
    }

    stmt->reset();

    return bytes;
}

QVector<TrafTimeBytes> StatManager::getTrafficRange(
        const char *sql, qint32 fromTime, qint32 toTime, qint64 appId)
{
    QVector<TrafTimeBytes> periods;

    SqliteStmt *stmt = getStmt(sql);

    stmt->bindInt(1, fromTime);
    stmt->bindInt(2, toTime);

    if (appId != 0) {
        stmt->bindInt64(3, appId);
    }

    while (stmt->step() == SqliteStmt::StepRow) {
        const TrafBytes bytes = { stmt->columnInt64(1), stmt->columnInt64(2) };

        periods.append({ stmt->columnInt(0), bytes });
    }

    stmt->reset();

    return periods;
}

TrafBytes StatManager::getTrafficDay()
{
    const qint32 trafDay = DateUtil::getUnixDay(DateUtil::getUnixTime());

    return getTrafficWithPending(StatSql::sqlSelectTrafDay, trafDay, m_trafDay);
}

TrafBytes StatManager::getTrafficMonth()
{
    const qint64 unixTime = DateUtil::getUnixTime();
    const qint32 trafMonth = DateUtil::getUnixMonth(unixTime, ini().monthStart());

    return getTrafficWithPending(StatSql::sqlSelectTrafMonth, trafMonth, m_trafMonth);
}

TrafBytes StatManager::getTrafficWithPending(
        const char *sql, qint32 trafTime, qint32 pendingTrafTime)
{
    TrafBytes bytes = getTraffic(sql, trafTime);

    if (trafTime == pendingTrafTime) {
        bytes += m_pendingTraf.sum;
    }

    return bytes;
}

bool StatManager::exportBackup(const QString &path)
{
    FileUtil::makePath(path);

    const QString outPath = FileUtil::pathSlash(path);

    // Export DB
    if (!exportMasterBackup(outPath)) {
        qCWarning(LC) << "Export error:" << path;
        return false;
    }

    return true;
}

bool StatManager::exportMasterBackup(const QString &path)
{
    flushTraffic();

    // Export Db
    if (!backupDbFile(path)) {
        qCWarning(LC) << "Export Db error:" << sqliteDb()->errorMessage();
        return false;
    }

    return true;
}

bool StatManager::importBackup(const QString &path)
{
    const QString inPath = FileUtil::pathSlash(path);

    // An old backup may have no statistics
    if (!FileUtil::fileExists(backupDbFilePath(inPath)))
        return true;

    // Import DB
    if (!importMasterBackup(inPath)) {
        qCWarning(LC) << "Import error:" << path;
        return false;
    }

    return true;
}

bool StatManager::importMasterBackup(const QString &path)
{
    // Import Db
    SqliteDb::MigrateOptions opt = migrateOptions();

    opt.backupFilePath = backupDbFilePath(path);

    if (!sqliteDb()->import(opt))
        return false;

    // Its app ids are of the replaced DB
    clearPendingTraffic();
    clearAppIdCache();

    return true;
}

SqliteStmt *StatManager::getStmt(const char *sql)
{
    return sqliteDb()->stmt(sql);
}

SqliteStmt *StatManager::getTrafficStmt(const char *sql, qint32 trafTime)
{
    SqliteStmt *stmt = getStmt(sql);

    stmt->bindInt(1, trafTime);

    return stmt;
}

SqliteStmt *StatManager::getIdStmt(const char *sql, qint64 id)
{
    SqliteStmt *stmt = getStmt(sql);

    stmt->bindInt64(1, id);

    return stmt;
}
