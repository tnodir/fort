#include "pendingconnmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbutil.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appfilemanager.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/firewallconf.h>
#include <driver/drivercommon.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <log/logentryconn.h>
#include <log/logentrypendingdecided.h>
#include <util/conf/confbuffer.h>
#include <util/dateutil.h>

#include "deleteflowconnsjob.h"
#include "deletetimedoutconnsjob.h"
#include "logpendingconnjob.h"
#include "statsql.h"

namespace {

const QLoggingCategory LC("pendingConn");

inline constexpr int timerPeriodMsec = 1000;

bool updateDriver(QByteArray &buf, quint32 code)
{
    auto driverManager = Fort::driverManager();

    if (!driverManager->writePending(buf, code)) {
        qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();
        return false;
    }

    return true;
}

/* By its action or as the alerted one by the "Ask to Connect" Filter Mode, as the driver asks it */
bool isAppAsked(const App &app)
{
    return app.ask || (app.isAlertAsked() && Fort::conf().askToConnect());
}

quint32 decisionIoctl(PendingConnManager::ConnDecision decision)
{
    switch (decision) {
    case PendingConnManager::ConnBlock:
        return DriverCommon::ioctlBlockPending();
    case PendingConnManager::ConnAllow:
        return DriverCommon::ioctlAllowPending();
    default: // Continue
        return DriverCommon::ioctlReauthPending();
    }
}

/* The driver finds the flows by the binary search */
bool updateDriverFlows(QVector<quint64> flowIds, quint32 code)
{
    std::sort(flowIds.begin(), flowIds.end());

    QByteArray buf((const char *) flowIds.constData(), flowIds.size() * sizeof(quint64));

    return updateDriver(buf, code);
}

}

PendingConnManager::PendingConnManager(
        const QString &filePath, QObject *parent, quint32 openFlags) :
    StatConnManager(filePath, parent, openFlags)
{
}

bool PendingConnManager::logConn(const LogEntryConn &entry, bool urgent)
{
    if (!StatConnManager::logConn(entry, urgent))
        return false;

    m_lastConnTime = entry.connTime();

    if (!m_timer.isActive()) {
        m_timer.start();
    }

    return true;
}

void PendingConnManager::logPendingDecided(const LogEntryPendingDecided &entry)
{
    // Processed after the queued logging: finds the connection logged before
    enqueueJob(WorkerJobPtr(new DeleteFlowConnsJob({ entry.flowId() })));
}

bool PendingConnManager::decideConn(qint64 connId, ConnDecision decision)
{
    const auto list = DbQuery(roSqliteDb())
                              .sql(StatSql::sqlSelectConnFlow)
                              .vars({ connId, expireTime() })
                              .execute(2)
                              .toList();

    const quint64 flowId = list.value(0).toULongLong();
    const bool inbound = list.value(1).toBool();

    if (flowId == 0)
        return false;

    // The inbound one's flow id is changed by its re-injection: allowed by the filters only
    if (decision == ConnAllow && inbound)
        return false;

    // The not decided connection stays pending till its timeout
    if (!updateDriverFlows({ flowId }, decisionIoctl(decision)))
        return false;

    deleteConns({ connId });

    return true;
}

QVector<qint64> PendingConnManager::decideConns(
        const QVector<qint64> &connIds, ConnDecision decision)
{
    QVector<qint64> decidedConnIds;

    for (const qint64 connId : connIds) {
        if (decideConn(connId, decision)) {
            decidedConnIds.append(connId);
        }
    }

    return decidedConnIds;
}

bool PendingConnManager::allowProcess(quint32 processId, quint32 seconds)
{
    if (processId == 0)
        return false;

    ConfBuffer confBuf;
    confBuf.writeProcAllow(processId, seconds);

    // The driver reauthorizes the process's pending connections
    if (!updateDriver(confBuf.buffer(), DriverCommon::ioctlAllowProc()))
        return false;

    deleteProcessConns(processId);

    return true;
}

ConnApp PendingConnManager::oldestConnApp(
        const std::function<isConnAppSkippedCallback> &isSkipped) const
{
    SqliteStmt stmt;
    if (!DbQuery(roSqliteDb())
                    .sql(StatSql::sqlSelectPendingConnApps)
                    .vars({ expireTime() })
                    .prepare(stmt))
        return {};

    while (stmt.step() == SqliteStmt::StepRow) {
        const ConnApp app = {
            .confAppId = stmt.columnInt64(0),
            .appPath = stmt.columnText(1),
        };

        if (!isSkipped(app, /*lastConnTime=*/stmt.columnInt64(2)))
            return app;
    }

    return {};
}

int PendingConnManager::appConnsCount(const App &app) const
{
    return DbQuery(roSqliteDb())
            .sql(StatSql::sqlSelectAppPendingConnsCount)
            .vars({ DbVar::nullable(app.appId), DbVar::nullable(app.connFilterPath()),
                    expireTime() })
            .execute()
            .toInt();
}

qint64 PendingConnManager::expireTime()
{
    return DateUtil::getUnixTime() - Fort::conf().askToConnectSeconds();
}

void PendingConnManager::setupWorker()
{
    StatConnManager::setupWorker();

    m_timer.setInterval(timerPeriodMsec);

    connect(&m_timer, &QTimer::timeout, this, &PendingConnManager::deleteTimedOutConns);

    connect(this, &PendingConnManager::timedOutConnsDeleted, this,
            &PendingConnManager::blockTimedOutConns);
}

void PendingConnManager::setupConfManager()
{
    auto confAppManager = Fort::dependency<ConfAppManager>();

    connect(confAppManager, &ConfAppManager::appsDriverUpdated, this,
            &PendingConnManager::reauthApps);
}

LogConnJob *PendingConnManager::createLogConnJob(const LogEntryConn &entry) const
{
    return new LogPendingConnJob(entry);
}

const char *PendingConnManager::migrationsSqlDir() const
{
    return ":/stat/migrations/conn_pending";
}

void PendingConnManager::checkClearConnOnStartup()
{
    /* The pending connections don't survive the restart: recreate the DB by the current schema */
    removeDbFiles();
}

void PendingConnManager::reauthApps(const QVector<qint64> &appIdList)
{
    auto confAppManager = Fort::confAppManager();

    for (const qint64 appId : appIdList) {
        const App app = confAppManager->appById(appId);

        // The asked program's pending connections are kept
        if (app.isValid() && !isAppAsked(app)) {
            reauthAppConns(app);
        }
    }
}

void PendingConnManager::reauthAppConns(const App &app)
{
    /* The driver reauthorizes the ones asked by the data of a program checking the files itself, as
     * it gets the processes' files checked, and logs them as decided */
    const bool withAppAsked = !app.hasFileChecks(Fort::appFileManager()->fileChangeAskMode());

    // The blocked program's connections asked by a Rule are blocked too
    const bool withRuleAsked = app.blocked;

    if (!withAppAsked && !withRuleAsked)
        return;

    SqliteStmt stmt;
    if (!DbQuery(roSqliteDb())
                    .sql(StatSql::sqlSelectAppPendingConns)
                    .vars({ app.appId, app.connFilterPath(), expireTime(), withAppAsked,
                            withRuleAsked })
                    .prepare(stmt))
        return;

    QVector<qint64> connIds;
    QVector<quint64> flowIds;

    while (stmt.step() == SqliteStmt::StepRow) {
        connIds.append(stmt.columnInt64(0));
        flowIds.append(stmt.columnInt64(1));
    }

    if (connIds.isEmpty())
        return;

    if (!updateDriverFlows(flowIds, DriverCommon::ioctlReauthPending()))
        return;

    deleteConns(connIds);
}

void PendingConnManager::deleteProcessConns(quint32 processId)
{
    SqliteStmt stmt;
    if (!DbQuery(roSqliteDb())
                    .sql(StatSql::sqlSelectProcPendingConnIds)
                    .vars({ processId })
                    .prepare(stmt))
        return;

    deleteConns(DbUtil::stepIds(&stmt));
}

void PendingConnManager::deleteTimedOutConns()
{
    const qint64 expireTime = PendingConnManager::expireTime();

    // Processed after the queued logging: finds all the logged connections
    enqueueJob(WorkerJobPtr(new DeleteTimedOutConnsJob(expireTime)));

    /* All the logged connections are timed out */
    if (m_lastConnTime <= expireTime) {
        m_timer.stop();
    }
}

void PendingConnManager::blockTimedOutConns(const QVector<quint64> &flowIds)
{
    updateDriverFlows(flowIds, DriverCommon::ioctlTimeoutPending());

    emitConnChanged();
}
