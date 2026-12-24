#include "conntrafids.h"

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include "conntrafsql.h"

ConnTrafIds::ConnTrafIds(SqliteDb *sqliteDb) : m_sqliteDb(sqliteDb) { }

bool ConnTrafIds::setTrafHour(qint32 trafHour)
{
    if (m_trafHour == trafHour)
        return true;

    clear();

    const bool ok = DbQuery(m_sqliteDb)
                            .sql(ConnTrafSql::sqlSelectHourHosts)
                            .vars({ trafHour })
                            .walkRows([&](const SqliteStmt &stmt) {
                                const qint64 hostId = stmt.columnInt64(1);

                                m_appHostIds[stmt.columnInt64(0)].insert(hostId);
                                m_hostIds.insert(stmt.columnText(2), hostId);
                                return true;
                            });

    if (ok) {
        m_trafHour = trafHour;
    }

    return ok;
}

void ConnTrafIds::clear()
{
    m_trafHour = 0;

    m_appIds.clear();
    m_hostIds.clear();
    m_appHostIds.clear();
}

qint64 ConnTrafIds::appId(const QString &path, quint32 confAppId)
{
    const auto it = m_appIds.constFind(path);
    if (it != m_appIds.constEnd()) {
        return *it;
    }

    const qint64 id =
            upsertId(ConnTrafSql::sqlUpsertApp, { DbVar::nullable(confAppId), path, m_trafHour });

    if (id != InvalidId) {
        m_appIds.insert(path, id);
    }

    return id;
}

qint64 ConnTrafIds::hostId(qint64 appId, const QString &name)
{
    QSet<qint64> &appHostIds = m_appHostIds[appId];

    qint64 id = m_hostIds.value(name, InvalidId);
    if (id != InvalidId && appHostIds.contains(id))
        return id;

    if (appHostIds.size() >= MaxAppHostCount)
        return OtherHostId;

    if (id == InvalidId) {
        id = upsertId(ConnTrafSql::sqlUpsertHost, { name, m_trafHour });
        if (id == InvalidId)
            return InvalidId;

        m_hostIds.insert(name, id);
    }

    appHostIds.insert(id);

    return id;
}

qint64 ConnTrafIds::upsertId(const char *sql, const QVariantList &vars)
{
    qint64 id = InvalidId;

    SqliteStmt *stmt = m_sqliteDb->stmt(sql);

    if (stmt->bindVars(vars) && stmt->step() == SqliteStmt::StepRow) {
        id = stmt->columnInt64();
    }
    stmt->reset();

    return id;
}
