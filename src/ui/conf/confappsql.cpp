#include "confappsql.h"

#include <sqlite/dbvar.h>
#include <sqlite/sqlitestmt.h>

#include "app.h"

#define SELECT_APP_FIELDS                                                                          \
    "    t.app_id,"                                                                                \
    "    t.origin_path,"                                                                           \
    "    t.path,"                                                                                  \
    "    t.icon_path,"                                                                             \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.is_wildcard,"                                                                           \
    "    t.apply_parent,"                                                                          \
    "    t.apply_child,"                                                                           \
    "    t.apply_spec_child,"                                                                      \
    "    t.kill_child,"                                                                            \
    "    t.block_inbound,"                                                                         \
    "    t.block_outbound,"                                                                        \
    "    t.block_inet,"                                                                            \
    "    t.block_lan,"                                                                             \
    "    t.parked,"                                                                                \
    "    t.log_stat,"                                                                              \
    "    t.log_allowed_conn,"                                                                      \
    "    t.log_blocked_conn,"                                                                      \
    "    t.blocked,"                                                                               \
    "    t.ask,"                                                                                   \
    "    t.kill_process,"                                                                          \
    "    t.groups_mask,"                                                                           \
    "    t.in_limit_enabled,"                                                                      \
    "    t.out_limit_enabled,"                                                                     \
    "    t.in_limit_id,"                                                                           \
    "    t.out_limit_id,"                                                                          \
    "    t.proxy_id,"                                                                              \
    "    t.bind_id,"                                                                               \
    "    t.accept_zones,"                                                                          \
    "    t.reject_zones,"                                                                          \
    "    t.filters_text,"                                                                          \
    "    t.publisher_id,"                                                                          \
    "    t.trust_publisher,"                                                                       \
    "    t.check_file_changes,"                                                                    \
    "    " APP_FILE_FIELDS ","                                                                     \
    "    (SELECT group_concat(r.rule_id ORDER BY r.order_index)"                                   \
    "      FROM app_rule r WHERE r.app_id = t.app_id) AS rule_ids,"                                \
    "    t.end_action,"                                                                            \
    "    t.end_time,"                                                                              \
    "    t.creat_time,"                                                                            \
    "    (alert.app_id IS NOT NULL) as alerted,"                                                   \
    "    alert.file_path,"                                                                         \
    "    " SQL_APP_PUBLISHER_ALLOWED " AS publisher_allowed"

// The snapshot of the exact path's file, of the mask's alerted one
#define SELECT_APP_TABLES                                                                          \
    "  FROM app t"                                                                                 \
    "    LEFT JOIN app_alert alert ON alert.app_id = t.app_id"                                     \
    "    LEFT JOIN app_file f ON f.app_id = t.app_id"                                              \
    "      AND f.path = CASE t.is_wildcard WHEN 0 THEN t.path ELSE alert.file_path END"

// The values are bound as ConfAppManager::beginAddOrUpdateApp() orders them
#define UPDATE_APP_FIELDS                                                                          \
    "    origin_path = ?2,"                                                                        \
    "    icon_path = ?4, name = ?5, notes = ?6, is_wildcard = ?7,"                                 \
    "    apply_parent = ?8, apply_child = ?9, apply_spec_child = ?10,"                             \
    "    kill_child = ?11, block_inbound = ?12, block_outbound = ?13,"                             \
    "    block_inet = ?14, block_lan = ?15, parked = ?16,"                                         \
    "    log_stat = ?17, log_allowed_conn = ?18,"                                                  \
    "    log_blocked_conn = ?19, blocked = ?20, ask = ?21,"                                        \
    "    kill_process = ?22, groups_mask = ?23,"                                                   \
    "    in_limit_enabled = ?24, out_limit_enabled = ?25,"                                         \
    "    in_limit_id = ?26, out_limit_id = ?27, proxy_id = ?28,"                                   \
    "    bind_id = ?29,"                                                                           \
    "    accept_zones = ?30, reject_zones = ?31,"                                                  \
    "    filters_text = ?32, publisher_id = ?33, trust_publisher = ?34,"                           \
    "    check_file_changes = ?35,"                                                                \
    "    end_action = ?36, end_time = ?37"

const char *const ConfAppSql::sqlSelectApp = "SELECT" SELECT_APP_FIELDS SELECT_APP_TABLES;

const char *const ConfAppSql::sqlSelectAppById =
        "SELECT" SELECT_APP_FIELDS SELECT_APP_TABLES "  WHERE t.app_id = ?1;";

const char *const ConfAppSql::sqlSelectApps =
        "SELECT" SELECT_APP_FIELDS SELECT_APP_TABLES "  ORDER BY t.is_wildcard, t.path;";

const char *const ConfAppSql::sqlSelectAppsToPurge = "SELECT app_id, path FROM app"
                                                     "  WHERE is_wildcard = 0 AND parked = 0;";

const char *const ConfAppSql::sqlSelectAppsWithParked = "SELECT app_id, path FROM app"
                                                        "  WHERE is_wildcard = 0;";

const char *const ConfAppSql::sqlSelectMinEndApp = "SELECT MIN(end_time) FROM app"
                                                   "  WHERE end_time != 0;";

// The trusted publishers' exact Programs are alerted in the Programs list only
const char *const ConfAppSql::sqlSelectAskedAppAlertIds =
        "SELECT t.app_id FROM app_alert alert"
        "    JOIN app t ON t.app_id = alert.app_id"
        "  WHERE t.trust_publisher = 0 OR t.is_wildcard = 1"
        "  ORDER BY alert.app_id DESC;";

const char *const ConfAppSql::sqlSelectEndedApps =
        "SELECT" SELECT_APP_FIELDS SELECT_APP_TABLES "  WHERE end_time <= ?1;";

const char *const ConfAppSql::sqlSelectAppIdByPath = "SELECT app_id FROM app WHERE path = ?1;";

const char *const ConfAppSql::sqlSelectNoSnapshotAppPaths =
        "SELECT t.path FROM app t"
        "    LEFT JOIN app_file f ON f.app_id = t.app_id AND f.path = t.path"
        "  WHERE t.is_wildcard = 0 AND t.check_file_changes = 1 AND f.app_id IS NULL;";

const char *const ConfAppSql::sqlSelectAppFile =
        "SELECT " APP_FILE_FIELDS "  FROM app_file WHERE app_id = ?1 AND path = ?2;";

const char *const ConfAppSql::sqlSelectAppFilePaths =
        "SELECT path FROM app_file WHERE app_id = ?1;";

const char *const ConfAppSql::sqlSelectPublisherAppFiles =
        "SELECT " APP_FILE_FIELDS "  FROM app_file"
        "  WHERE app_id = ?1 AND file_signer = ?2 AND signer_root IS ?3"
        "    AND substr(path, -length(?4)) = ?4;";

const char *const ConfAppSql::sqlSelectMaskAppFiles =
        "SELECT " APP_FILE_FIELDS ", f.app_id, f.path"
        "  FROM app_file f"
        "    JOIN app t ON t.app_id = f.app_id"
        "  WHERE t.is_wildcard = 1"
        "  ORDER BY max(accept_time, ifnull(update_time, 0)) DESC;";

const char *const ConfAppSql::sqlUpsertApp =
        "INSERT INTO app(origin_path, path,"
        "    icon_path, name, notes, is_wildcard,"
        "    apply_parent, apply_child, apply_spec_child, kill_child,"
        "    block_inbound, block_outbound, block_inet, block_lan, parked, log_stat,"
        "    log_allowed_conn, log_blocked_conn, blocked, ask,"
        "    kill_process, groups_mask, in_limit_enabled,"
        "    out_limit_enabled, in_limit_id, out_limit_id, proxy_id, bind_id,"
        "    accept_zones, reject_zones, filters_text, publisher_id,"
        "    trust_publisher, check_file_changes, end_action, end_time, creat_time)"
        "  VALUES(?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13,"
        "    ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25, ?26,"
        "    ?27, ?28, ?29, ?30, ?31, ?32, ?33, ?34, ?35,"
        "    ?36, ?37, ?38)"
        "  ON CONFLICT(path) DO UPDATE"
        "  SET" UPDATE_APP_FIELDS "  RETURNING app_id;";

const char *const ConfAppSql::sqlUpdateApp =
        "UPDATE app"
        "  SET path = ?3," UPDATE_APP_FIELDS "  WHERE app_id = ?1"
        "  RETURNING app_id;";

const char *const ConfAppSql::sqlUpdateAppName = "UPDATE app SET name = ?2 WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpsertAppFile =
        "INSERT INTO app_file(app_id, path, " APP_FILE_FIELDS ")"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)"
        "  ON CONFLICT(app_id, path) DO UPDATE"
        "  SET (" APP_FILE_FIELDS ")"
        "    = (?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);";

const char *const ConfAppSql::sqlDeleteAppFile =
        "DELETE FROM app_file WHERE app_id = ?1 AND path = ?2;";

const char *const ConfAppSql::sqlDeleteOtherAppFiles =
        "DELETE FROM app_file WHERE app_id = ?1 AND path != ?2;";

const char *const ConfAppSql::sqlDeleteAppFiles = "DELETE FROM app_file WHERE app_id = ?1;";

const char *const ConfAppSql::sqlDeleteApp =
        "DELETE FROM app WHERE app_id = ?1 RETURNING is_wildcard, path;";

const char *const ConfAppSql::sqlInsertAppRule =
        "INSERT INTO app_rule(app_id, rule_id, order_index)"
        "  VALUES(?1, ?2, ?3);";

const char *const ConfAppSql::sqlDeleteAppRules = "DELETE FROM app_rule WHERE app_id = ?1;";

// The alert without a file takes the file alerted later
const char *const ConfAppSql::sqlInsertAppAlert =
        "INSERT INTO app_alert(app_id, file_path)"
        "  SELECT app_id, ?2 FROM app WHERE app_id = ?1"
        "  ON CONFLICT(app_id) DO UPDATE SET file_path = excluded.file_path"
        "    WHERE file_path IS NULL AND excluded.file_path IS NOT NULL;";

const char *const ConfAppSql::sqlResetAppAlertFile =
        "UPDATE app_alert SET file_path = NULL WHERE app_id = ?1 AND file_path = ?2;";

const char *const ConfAppSql::sqlDeleteAppAlert = "DELETE FROM app_alert WHERE app_id = ?1;";

const char *const ConfAppSql::sqlSelectAppAlertIds = "SELECT app_id FROM app_alert"
                                                     "  ORDER BY app_id DESC;";

const char *const ConfAppSql::sqlDeleteAppAlerts = "DELETE FROM app_alert;";

const char *const ConfAppSql::sqlResetAppTrustPublisher =
        SQL_RESET_TRUST_PUBLISHER " AND app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppBlocked =
        "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4,"
        "    publisher_id = ?5, trust_publisher = ?6, check_file_changes = ?7"
        "  WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppTimer =
        "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4,"
        "    publisher_id = ?5, trust_publisher = ?6, check_file_changes = ?7,"
        "    end_action = ?8, end_time = ?9"
        "  WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppGroups =
        "UPDATE app SET groups_mask = ?2 WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppProxy =
        "UPDATE app SET proxy_id = NULLIF(?2, 0) WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppBind =
        "UPDATE app SET bind_id = NULLIF(?2, 0) WHERE app_id = ?1;";

void ConfAppSql::fillAppFileSnapshot(AppFileSnapshot &snapshot, const SqliteStmt &stmt, int column)
{
    snapshot.version = stmt.columnText(column);
    snapshot.signer = stmt.columnText(column + 1);
    snapshot.signerRoot = stmt.columnText(column + 2);
    snapshot.subject = stmt.columnText(column + 3);
    snapshot.signStatus = stmt.columnInt(column + 4);
    snapshot.hash = stmt.columnBlob(column + 5);
    snapshot.acceptTime = stmt.columnDateTime(column + 6);
    snapshot.prevVersion = stmt.columnText(column + 7);
    snapshot.updateTime = stmt.columnDateTime(column + 8);
}

QVariantList ConfAppSql::appFileVars(
        qint64 appId, const QString &normPath, const AppFileSnapshot &snapshot)
{
    return {
        appId,
        normPath,
        DbVar::nullable(snapshot.version),
        DbVar::nullable(snapshot.signer),
        DbVar::nullable(snapshot.signerRoot),
        DbVar::nullable(snapshot.subject),
        snapshot.signStatus,
        DbVar::nullable(snapshot.hash),
        snapshot.acceptTime,
        DbVar::nullable(snapshot.prevVersion),
        DbVar::nullable(snapshot.updateTime),
    };
}
