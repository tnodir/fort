#include "confappbackup.h"

#include <QStringList>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include "confappsql.h"

namespace {

inline constexpr const char *appBackupColumns[] = { "origin_path", "path", "name", "notes",
    "is_wildcard", "apply_parent", "apply_child", "apply_spec_child", "kill_child", "block_inbound",
    "block_outbound", "lan_only", "parked", "log_stat", "log_allowed_conn", "log_blocked_conn",
    "blocked", "ask", "kill_process", "check_file_changes", "end_action", "end_time",
    "creat_time" };

struct AppBackupColumns
{
    QStringList names;
    QStringList values; // of the backup's app "ba"
};

/* An older backup may have less columns */
AppBackupColumns selectAppBackupColumns(const QStringList &backupColumns, const QString &schemaName)
{
    AppBackupColumns columns;

    for (const char *name : appBackupColumns) {
        const QLatin1String column(name);

        if (backupColumns.contains(column)) {
            columns.names.append(column);
            columns.values.append("ba." + QString(column));
        }
    }

    // The publishers are matched by their signers
    if (backupColumns.contains(QLatin1String("publisher_id"))) {
        columns.names.append("publisher_id");
        columns.values.append("(SELECT p.publisher_id FROM publisher p"
                              "  JOIN "
                + SqliteDb::entityName(schemaName, "publisher")
                + " bp ON bp.signer = p.signer"
                  "  WHERE bp.publisher_id = ba.publisher_id)");
    }

    return columns;
}

bool importPublishersBackup(SqliteDb *sqliteDb, const QString &schemaName)
{
    const QString sql = "INSERT INTO publisher(signer, name, subject, roots)"
                        "  SELECT signer, name, subject, roots FROM "
            + SqliteDb::entityName(schemaName, "publisher")
            + " bp WHERE NOT EXISTS (SELECT 1 FROM publisher WHERE signer = bp.signer);";

    return DbQuery(sqliteDb).sql(sql).executeOk();
}

/* The trusts of the publishers matched by their signers: the existing ones are kept */
bool importTrustedPublishersBackup(SqliteDb *sqliteDb, const QString &schemaName)
{
    const QString sql = "INSERT INTO trusted_publisher(publisher_id, enabled)"
                        "  SELECT p.publisher_id, bt.enabled FROM "
            + SqliteDb::entityName(schemaName, "trusted_publisher") + " bt JOIN "
            + SqliteDb::entityName(schemaName, "publisher")
            + " bp ON bp.publisher_id = bt.publisher_id"
              "    JOIN publisher p ON p.signer = bp.signer"
              "  WHERE NOT EXISTS (SELECT 1 FROM trusted_publisher"
              "    WHERE publisher_id = p.publisher_id);";

    return DbQuery(sqliteDb).sql(sql).executeOk();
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

bool importAppsRows(SqliteDb *sqliteDb, const QString &schemaName, const QStringList &backupColumns)
{
    const AppBackupColumns columns = selectAppBackupColumns(backupColumns, schemaName);

    const QString sql = "INSERT INTO app(" + columns.names.join(", ") + ") SELECT "
            + columns.values.join(", ") + " FROM " + SqliteDb::entityName(schemaName, "app")
            + " ba WHERE NOT EXISTS (SELECT 1 FROM app WHERE path = ba.path);";

    return DbQuery(sqliteDb).sql(sql).executeOk();
}

}

bool ConfAppBackup::importApps(SqliteDb *sqliteDb, const QString &schemaName)
{
    const QStringList backupColumns = sqliteDb->columnNames("app", schemaName);
    const bool hasPublishers = backupColumns.contains(QLatin1String("publisher_id"));
    const bool hasTrustedPublishers =
            !sqliteDb->columnNames("trusted_publisher", schemaName).isEmpty();
    const bool hasAppFiles = !sqliteDb->columnNames("app_file", schemaName).isEmpty();

    const qint64 oldMaxAppId =
            DbQuery(sqliteDb).sql("SELECT MAX(app_id) FROM app;").execute().toLongLong();

    // Import publishers
    if (hasPublishers && !importPublishersBackup(sqliteDb, schemaName))
        return false;

    // Import the publishers' trusts
    if (hasTrustedPublishers && !importTrustedPublishersBackup(sqliteDb, schemaName))
        return false;

    // Import apps
    if (!importAppsRows(sqliteDb, schemaName, backupColumns))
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
