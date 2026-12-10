#include "confappsql.h"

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
    "    t.lan_only,"                                                                              \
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
    "    t.accept_zones,"                                                                          \
    "    t.reject_zones,"                                                                          \
    "    t.filters_text,"                                                                          \
    "    t.publisher_id,"                                                                          \
    "    t.check_file_changes,"                                                                    \
    "    f.file_version,"                                                                          \
    "    f.file_signer,"                                                                           \
    "    f.signer_subject,"                                                                        \
    "    f.sign_status,"                                                                           \
    "    f.file_hash,"                                                                             \
    "    f.accept_time,"                                                                           \
    "    f.prev_version,"                                                                          \
    "    f.prev_hash,"                                                                             \
    "    f.update_time,"                                                                           \
    "    (SELECT group_concat(r.rule_id ORDER BY r.order_index)"                                   \
    "      FROM app_rule r WHERE r.app_id = t.app_id) AS rule_ids,"                                \
    "    t.end_action,"                                                                            \
    "    t.end_time,"                                                                              \
    "    (alert.app_id IS NOT NULL) as alerted"

// The snapshot of the exact path's file
#define SELECT_APP_TABLES                                                                          \
    "  FROM app t"                                                                                 \
    "    LEFT JOIN app_alert alert ON alert.app_id = t.app_id"                                     \
    "    LEFT JOIN app_file f ON f.app_id = t.app_id AND f.path = t.path AND t.is_wildcard = 0"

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

const char *const ConfAppSql::sqlSelectMaxAlertAppId = "SELECT MAX(app_id) FROM app_alert;";

const char *const ConfAppSql::sqlSelectEndedApps =
        "SELECT" SELECT_APP_FIELDS SELECT_APP_TABLES "  WHERE end_time <= ?1;";

const char *const ConfAppSql::sqlSelectAppIdByPath = "SELECT app_id FROM app WHERE path = ?1;";

const char *const ConfAppSql::sqlSelectAppPathById = "SELECT path FROM app WHERE app_id = ?1;";

const char *const ConfAppSql::sqlSelectCheckFileAppPaths =
        "SELECT t.path, (f.app_id IS NOT NULL) FROM app t"
        "    LEFT JOIN app_file f ON f.app_id = t.app_id AND f.path = t.path"
        "  WHERE t.is_wildcard = 0 AND t.check_file_changes = 1;";

const char *const ConfAppSql::sqlSelectAppFile =
        "SELECT file_version, file_signer, signer_subject, sign_status, file_hash, accept_time,"
        "    prev_version, prev_hash, update_time"
        "  FROM app_file WHERE app_id = ?1 AND path = ?2;";

const char *const ConfAppSql::sqlSelectAppFilePaths =
        "SELECT path FROM app_file WHERE app_id = ?1;";

const char *const ConfAppSql::sqlSelectPublishers =
        "SELECT publisher_id, signer, name, subject FROM publisher ORDER BY name, signer;";

const char *const ConfAppSql::sqlSelectPublisherIdBySigner =
        "SELECT publisher_id FROM publisher WHERE signer = ?1;";

const char *const ConfAppSql::sqlSelectPublisherNameById =
        "SELECT name FROM publisher WHERE publisher_id = ?1;";

// The update of nothing returns the existing signer's id
const char *const ConfAppSql::sqlInsertPublisher = "INSERT INTO publisher(signer, name, subject)"
                                                   "  VALUES(?1, ?2, ?3) ON CONFLICT(signer)"
                                                   "  DO UPDATE SET signer = excluded.signer"
                                                   "  RETURNING publisher_id;";

const char *const ConfAppSql::sqlDeleteUnusedPublisher =
        "DELETE FROM publisher WHERE publisher_id = ?1"
        "  AND NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = ?1);";

const char *const ConfAppSql::sqlSelectPublisherAppIds =
        "SELECT app_id FROM app WHERE publisher_id = ?1 AND path IS NULL;";

const char *const ConfAppSql::sqlSelectPresetAppIds =
        "SELECT app_id FROM app WHERE preset_code = ?1;";

const char *const ConfAppSql::sqlUpsertApp =
        "INSERT INTO app(origin_path, path,"
        "    icon_path, name, notes, is_wildcard,"
        "    apply_parent, apply_child, apply_spec_child, kill_child,"
        "    block_inbound, block_outbound, lan_only, parked, log_stat,"
        "    log_allowed_conn, log_blocked_conn, blocked, ask,"
        "    kill_process, groups_mask, in_limit_enabled,"
        "    out_limit_enabled, in_limit_id, out_limit_id, proxy_id,"
        "    accept_zones, reject_zones, filters_text, publisher_id,"
        "    check_file_changes, end_action, end_time, creat_time)"
        "  VALUES(?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13,"
        "    ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25,"
        "    ?26, ?27, ?28, ?29, ?30, ?31, ?32, ?33, ?34, ?35)"
        "  ON CONFLICT(path) DO UPDATE"
        "  SET origin_path = ?2, icon_path = ?4,"
        "    name = ?5, notes = ?6, is_wildcard = ?7,"
        "    apply_parent = ?8, apply_child = ?9, apply_spec_child = ?10,"
        "    kill_child = ?11, block_inbound = ?12, block_outbound = ?13,"
        "    lan_only = ?14, parked = ?15,"
        "    log_stat = ?16, log_allowed_conn = ?17,"
        "    log_blocked_conn = ?18, blocked = ?19, ask = ?20,"
        "    kill_process = ?21, groups_mask = ?22,"
        "    in_limit_enabled = ?23, out_limit_enabled = ?24,"
        "    in_limit_id = ?25, out_limit_id = ?26, proxy_id = ?27,"
        "    accept_zones = ?28, reject_zones = ?29,"
        "    filters_text = ?30, publisher_id = ?31,"
        "    check_file_changes = ?32, end_action = ?33, end_time = ?34"
        "  RETURNING app_id;";

const char *const ConfAppSql::sqlUpdateApp =
        "UPDATE app"
        "  SET origin_path = ?2, path = ?3,"
        "    icon_path = ?4, name = ?5, notes = ?6, is_wildcard = ?7,"
        "    apply_parent = ?8, apply_child = ?9, apply_spec_child = ?10,"
        "    kill_child = ?11, block_inbound = ?12, block_outbound = ?13,"
        "    lan_only = ?14, parked = ?15,"
        "    log_stat = ?16, log_allowed_conn = ?17,"
        "    log_blocked_conn = ?18, blocked = ?19, ask = ?20,"
        "    kill_process = ?21, groups_mask = ?22,"
        "    in_limit_enabled = ?23, out_limit_enabled = ?24,"
        "    in_limit_id = ?25, out_limit_id = ?26, proxy_id = ?27,"
        "    accept_zones = ?28, reject_zones = ?29,"
        "    filters_text = ?30, publisher_id = ?31,"
        "    check_file_changes = ?32, end_action = ?33, end_time = ?34"
        "  WHERE app_id = ?1"
        "  RETURNING app_id;";

const char *const ConfAppSql::sqlUpdateAppName = "UPDATE app SET name = ?2 WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppPresetCode =
        "UPDATE app SET preset_code = ?2 WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpsertAppFile =
        "INSERT INTO app_file(app_id, path, file_version, file_signer, signer_subject,"
        "    sign_status, file_hash, accept_time, prev_version, prev_hash, update_time)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)"
        "  ON CONFLICT(app_id, path) DO UPDATE"
        "  SET file_version = ?3, file_signer = ?4, signer_subject = ?5,"
        "    sign_status = ?6, file_hash = ?7, accept_time = ?8, prev_version = ?9,"
        "    prev_hash = ?10, update_time = ?11;";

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

const char *const ConfAppSql::sqlInsertAppAlert = "INSERT OR IGNORE INTO app_alert(app_id)"
                                                  "  SELECT app_id FROM app WHERE app_id = ?1;";

const char *const ConfAppSql::sqlDeleteAppAlert = "DELETE FROM app_alert WHERE app_id = ?1;";

const char *const ConfAppSql::sqlSelectAppAlertIds = "SELECT app_id FROM app_alert"
                                                     "  ORDER BY app_id DESC;";

const char *const ConfAppSql::sqlDeleteAppAlerts = "DELETE FROM app_alert;";

const char *const ConfAppSql::sqlUpdateAppBlocked =
        "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4"
        "  WHERE app_id = ?1;";

const char *const ConfAppSql::sqlUpdateAppTimer =
        "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4,"
        "    end_action = ?5, end_time = ?6"
        "  WHERE app_id = ?1;";
