#include "logpendingconnjob.h"

#include <sqlite/sqlitestmt.h>

#include "statsql.h"

LogPendingConnJob::LogPendingConnJob(const LogEntryConn &entry) : LogConnJob(entry) { }

const char *LogPendingConnJob::sqlInsertConn() const
{
    return StatSql::sqlInsertPendingConn;
}

void LogPendingConnJob::bindConn(
        SqliteStmt *stmt, const LogEntryConn &entry, qint64 appId, qint64 inheritAppId) const
{
    LogConnJob::bindConn(stmt, entry, appId, inheritAppId);

    // The asked program may be alerted itself: only the Rule's alert is marked
    stmt->bindBool(ConnAlerted, entry.alerted());

    stmt->bindInt64(ConnFlowId, qint64(entry.flowId()));
    stmt->bindBool(ConnAppAsked, entry.appAsked());
}
