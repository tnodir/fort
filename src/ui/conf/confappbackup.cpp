#include "confappbackup.h"

#include <QStringList>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

namespace {

inline constexpr const char *appBackupColumns[] = { "origin_path", "path", "name", "notes",
    "is_wildcard", "apply_parent", "apply_child", "apply_spec_child", "kill_child", "block_inbound",
    "block_outbound", "block_inet", "block_lan", "parked", "log_stat", "log_allowed_conn",
    "log_blocked_conn", "blocked", "ask", "kill_process", "end_action", "end_time", "creat_time" };

/* An older backup may have less columns */
QStringList appBackupColumnNames(const QStringList &backupColumns)
{
    QStringList columns;
    for (const char *name : appBackupColumns) {
        const QLatin1String column(name);

        if (backupColumns.contains(column)) {
            columns.append(column);
        }
    }

    return columns;
}

bool importAppsRows(SqliteDb *sqliteDb, const QString &schemaName)
{
    const QStringList backupColumns = sqliteDb->columnNames("app", schemaName);

    QStringList columns = appBackupColumnNames(backupColumns);
    QStringList srcColumns = columns;

    // COMPAT: The "block_inet" column was named "lan_only"
    if (backupColumns.contains("lan_only")) {
        columns.append("block_inet");
        srcColumns.append("lan_only");
    }

    const QString sql = "INSERT INTO app(" + columns.join(", ") + ") SELECT "
            + srcColumns.join(", ") + " FROM " + SqliteDb::entityName(schemaName, "app")
            + " ba WHERE NOT EXISTS (SELECT 1 FROM app WHERE path = ba.path);";

    return DbQuery(sqliteDb).sql(sql).executeOk();
}

}

bool ConfAppBackup::importApps(SqliteDb *sqliteDb, const QString &schemaName)
{
    const qint64 oldMaxAppId =
            DbQuery(sqliteDb).sql("SELECT MAX(app_id) FROM app;").execute().toLongLong();

    // Import apps
    if (!importAppsRows(sqliteDb, schemaName))
        return false;

    // Add alerts
    return DbQuery(sqliteDb)
            .sql("INSERT INTO app_alert(app_id) SELECT app_id FROM app WHERE app_id > ?1;")
            .vars({ oldMaxAppId })
            .executeOk();
}
