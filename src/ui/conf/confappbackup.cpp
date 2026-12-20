#include "confappbackup.h"

#include <QStringList>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include "confappsql.h"

namespace {

inline constexpr const char *appBackupColumns[] = { "origin_path", "path", "name", "notes",
    "is_wildcard", "apply_parent", "apply_child", "apply_spec_child", "kill_child", "block_inbound",
    "block_outbound", "block_inet", "block_lan", "parked", "log_stat", "log_allowed_conn",
    "log_blocked_conn", "blocked", "ask", "kill_process", "check_file_changes", "end_action",
    "end_time", "creat_time" };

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

/* The publishers aren't imported: their Programs' files are checked by the snapshots instead */
QStringList appBackupColumnValues(const QStringList &backupColumns, QStringList columns)
{
    if (backupColumns.contains("trust_publisher")) {
        columns.replaceInStrings("check_file_changes", "max(check_file_changes, trust_publisher)");
    }

    return columns;
}

/* The imported Programs' files' snapshots, the Programs matched by their paths */
bool importAppFilesBackup(SqliteDb *sqliteDb, const QString &schemaName, qint64 oldMaxAppId)
{
    const QString sql = "INSERT INTO app_file(app_id, path, " APP_FILE_FIELDS ")"
                        "  SELECT a.app_id, bf.path, " APP_FILE_FIELDS "  FROM "
            + SqliteDb::entityName(schemaName, "app_file") + " bf JOIN "
            + SqliteDb::entityName(schemaName, "app")
            + " ba ON ba.app_id = bf.app_id"
              "    JOIN app a ON a.path = ba.path"
              "  WHERE a.app_id > ?1;";

    return DbQuery(sqliteDb).sql(sql).vars({ oldMaxAppId }).executeOk();
}

bool importAppsRows(SqliteDb *sqliteDb, const QString &schemaName)
{
    const QStringList backupColumns = sqliteDb->columnNames("app", schemaName);

    QStringList columns = appBackupColumnNames(backupColumns);
    QStringList srcColumns = appBackupColumnValues(backupColumns, columns);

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
    const bool hasAppFiles = !sqliteDb->columnNames("app_file", schemaName).isEmpty();

    const qint64 oldMaxAppId =
            DbQuery(sqliteDb).sql("SELECT MAX(app_id) FROM app;").execute().toLongLong();

    // Import apps
    if (!importAppsRows(sqliteDb, schemaName))
        return false;

    // Import the files' snapshots
    if (hasAppFiles && !importAppFilesBackup(sqliteDb, schemaName, oldMaxAppId))
        return false;

    // Add alerts
    return DbQuery(sqliteDb)
            .sql("INSERT INTO app_alert(app_id) SELECT app_id FROM app WHERE app_id > ?1;")
            .vars({ oldMaxAppId })
            .executeOk();
}
