#include "statconnmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <util/fileutil.h>

#include "deleteappconnsjob.h"
#include "deleteconnidsjob.h"
#include "deleteconnjob.h"
#include "logconnjob.h"
#include "optimizeconndbjob.h"
#include "statconnworker.h"
#include "statsql.h"
#include "updateconnhostsjob.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("statConn");

inline constexpr int DATABASE_USER_VERSION = 15;

// The DNS Client's answers' events come later than their connections' log
inline constexpr qint64 hostWaitMsecs = 5 * 1000;

bool migrateFunc(SqliteDb *db, int version, bool isNewDb, void *ctx)
{
    Q_UNUSED(db);
    Q_UNUSED(version);
    Q_UNUSED(isNewDb);
    Q_UNUSED(ctx);

#if 0
    if (isNewDb) {
        // COMPAT: DB schema
        return true;
    }
#endif

    return true;
}

}

StatConnManager::StatConnManager(const QString &filePath, QObject *parent, quint32 openFlags) :
    WorkerManager(parent),
    m_sqliteDb(new SqliteDb(filePath, openFlags)),
    m_roSqliteDb((openFlags == 0 || (openFlags & SqliteDb::OpenReadWrite) != 0)
                    ? SqliteDbPtr::create(filePath, SqliteDb::OpenDefaultReadOnly)
                    : m_sqliteDb),
    m_hostWaits(hostWaitMsecs),
    m_connChangedTimer(500)
{
    connect(&m_connChangedTimer, &QTimer::timeout, this, &StatConnManager::connChanged);
}

void StatConnManager::emitConnChanged()
{
    m_connChangedTimer.startTrigger();
}

void StatConnManager::setUp()
{
    setupWorker();
    setupConfManager();

    checkClearConnOnStartup();

    if (setupDb()) {
        m_lastConnId = lastConnId();

        setupDbTemporary();
    }
}

void StatConnManager::tearDown()
{
    checkClearConnOnExit();

    abortWorkers();
}

bool StatConnManager::logConn(const LogEntryConn &entry, bool urgent)
{
    if (!canLogConn(entry))
        return false;

    constexpr int maxJobCount = 16;
    if (!urgent && jobCount() >= maxJobCount)
        return false; // drop excessive data

    enqueueJob(WorkerJobPtr(createLogConnJob(entry)));

    if (!entry.remoteHostOfProcess()) {
        waitConnHost(entry);
    }

    return true;
}

void StatConnManager::updateConnHost(const ProcessIpKey &key, const QString &name)
{
    const std::optional<qint64> connIdMin = m_hostWaits.take(key);
    if (!connIdMin)
        return;

    const UpdateConnHostsJob::ConnHost connHost = {
        .connIdMin = *connIdMin,
        .key = key,
        .name = name,
    };

    enqueueJob(WorkerJobPtr(new UpdateConnHostsJob(connHost)));
}

void StatConnManager::deleteConn(qint64 connIdTo)
{
    if (connIdTo <= 0) {
        clear(); // remove jobs, because we delete all connections
    }

    enqueueJob(WorkerJobPtr(new DeleteConnJob(connIdTo)));
}

void StatConnManager::deleteConns(const QVector<qint64> &connIds)
{
    if (connIds.isEmpty())
        return;

    enqueueJob(WorkerJobPtr(new DeleteConnIdsJob(connIds)));
}

void StatConnManager::deleteAppConns(qint64 confAppId, const QString &appPath)
{
    enqueueJob(WorkerJobPtr(new DeleteAppConnsJob(confAppId, appPath)));
}

void StatConnManager::optimizeDb()
{
    // The worker's thread writes the DB
    enqueueJob(WorkerJobPtr(new OptimizeConnDbJob()));
}

qint64 StatConnManager::lastConnId() const
{
    return DbQuery(roSqliteDb()).sql(StatSql::sqlSelectMaxConnId).execute().toLongLong();
}

void StatConnManager::getConnIdRange(SqliteDb *db, qint64 &connIdMin, qint64 &connIdMax)
{
    const auto vars = DbQuery(db).sql(StatSql::sqlSelectMinMaxConnId).execute(2).toList();

    connIdMin = vars.value(0).toLongLong();
    connIdMax = vars.value(1).toLongLong();
}

void StatConnManager::onLogConnFinished(int count, qint64 newConnId)
{
    if (newConnId > 0) {
        m_lastConnId = newConnId;
    }

    emitConnChanged();

    if (m_keepCount <= 0)
        return;

    constexpr int connIncMax = 99;

    m_connInc += count;
    if (m_connInc < connIncMax)
        return;

    m_connInc = 0;

    qint64 idMin, idMax;
    getConnIdRange(roSqliteDb(), idMin, idMax);

    const qint64 idMinKeep = idMax - m_keepCount;
    if (idMinKeep > 0 && idMinKeep > idMin) {
        deleteConn(idMinKeep);
    }
}

void StatConnManager::onDeleteConnFinished(qint64 connIdTo)
{
    /* The conn_id-s are reused after the table's clearing */
    if (connIdTo <= 0) {
        resetHostWaitsConnIds();

        emit connCleared();
    }

    emitConnChanged();
}

void StatConnManager::onShiftConnIdsFinished(qint64 connIdFrom)
{
    m_lastConnId = lastConnId();

    shiftHostWaitsConnIds(connIdFrom);

    emit connIdsShifted();
}

void StatConnManager::waitConnHost(const LogEntryConn &entry)
{
    const ProcessIpKey key = entry.remoteIpKey();

    // The older connections' wait goes on
    const qint64 connIdMin = m_hostWaits.value(key, m_lastConnId);

    m_hostWaits.insert(key, connIdMin, QDeadlineTimer(hostWaitMsecs));
}

void StatConnManager::resetHostWaitsConnIds()
{
    m_lastConnId = 0;

    m_hostWaits.forEachValue([](qint64 &connIdMin) { connIdMin = 0; });
}

void StatConnManager::shiftHostWaitsConnIds(qint64 connIdFrom)
{
    // The ids after the first deleted one are shifted down
    const qint64 connIdMax = connIdFrom - 1;

    m_hostWaits.forEachValue([=](qint64 &connIdMin) { connIdMin = qMin(connIdMin, connIdMax); });
}

WorkerObject *StatConnManager::createWorker()
{
    return new StatConnWorker(this);
}

void StatConnManager::setupWorker()
{
    setMaxWorkersCount(1);

    connect(this, &StatConnManager::logConnFinished, this, &StatConnManager::onLogConnFinished);
    connect(this, &StatConnManager::deleteConnFinished, this,
            &StatConnManager::onDeleteConnFinished);
    connect(this, &StatConnManager::shiftConnIdsFinished, this,
            &StatConnManager::onShiftConnIdsFinished);
}

void StatConnManager::setupConfManager()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::confChanged, this, &StatConnManager::setupByConf);
    connect(confManager, &ConfManager::iniChanged, this, &StatConnManager::setupByConfIni);
}

bool StatConnManager::canLogConn(const LogEntryConn &entry) const
{
    return entry.blocked() ? m_logBlockedConn : m_logAllowedConn;
}

LogConnJob *StatConnManager::createLogConnJob(const LogEntryConn &entry) const
{
    return new LogConnJob(entry);
}

const char *StatConnManager::migrationsSqlDir() const
{
    return ":/stat/migrations/conn";
}

bool StatConnManager::setupDb()
{
    SqliteDb::MigrateOptions opt = {
        .sqlDir = migrationsSqlDir(),
        .version = DATABASE_USER_VERSION,
        .recreate = true,
        .migrateFunc = &migrateFunc,
    };

    if (!sqliteDb()->openAndMigrate(opt))
        return false;

    if (roSqliteDb() != sqliteDb()) {
        if (!roSqliteDb()->open()) {
            qCCritical(LC) << "File open error:" << roSqliteDb()->filePath()
                           << roSqliteDb()->errorMessage();
            return false;
        }
    }

    return true;
}

void StatConnManager::setupByConf()
{
    const auto &conf = Fort::conf();

    m_logAllowedConn = conf.logAllowedConn();
    m_logBlockedConn = conf.logBlockedConn();
}

void StatConnManager::setupByConfIni()
{
    const auto &ini = Fort::ini();

    const bool wasDbTemporary = isDbTemporary();

    m_clearOnExit = ini.connClearOnExit();
    m_keepCount = ini.connKeepCount();

    if (isDbTemporary() != wasDbTemporary) {
        setupDbTemporary();
    }
}

void StatConnManager::setupDbTemporary()
{
    if (sqliteDb()->isReadOnly())
        return;

    setDbTemporary(isDbTemporary());
}

void StatConnManager::checkClearConnOnStartup()
{
    m_clearOnExit = ini().connClearOnExit();

    if (!isDbTemporary())
        return;

    removeDbFilesToCleanOpen();
}

void StatConnManager::checkClearConnOnExit()
{
    if (!isDbTemporary())
        return;

    deleteConn();

    runQueuedJobs();
}
