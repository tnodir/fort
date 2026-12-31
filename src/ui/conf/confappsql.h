#ifndef CONFAPPSQL_H
#define CONFAPPSQL_H

#include <QVariantList>

class SqliteStmt;

struct AppFileSnapshot;

// The file's snapshot's columns, as fillAppFileSnapshot() and appFileVars() order them: named so in
// the app_file table only
#define APP_FILE_FIELDS                                                                            \
    "file_version, file_signer, signer_root, signer_subject, sign_status, file_hash,"              \
    " accept_time, prev_version, update_time"

inline constexpr int APP_FILE_FIELDS_COUNT = 9;

// The Program (t) is allowed by its trusted publisher
#define SQL_APP_PUBLISHER_ALLOWED                                                                  \
    "(t.trust_publisher = 1 AND EXISTS(SELECT 1 FROM trusted_publisher tp"                         \
    "  WHERE tp.publisher_id = t.publisher_id AND tp.enabled = 1))"

// As App::resetTrustPublisher()
#define SQL_RESET_TRUST_PUBLISHER                                                                  \
    "UPDATE app SET publisher_id = NULL, trust_publisher = 0, check_file_changes = 1"              \
    "  WHERE trust_publisher = 1 AND is_wildcard = 0"

class ConfAppSql
{
public:
    static const char *const sqlSelectApp; // without a WHERE
    static const char *const sqlSelectAppById;
    static const char *const sqlSelectApps;
    static const char *const sqlSelectAppsToPurge;
    static const char *const sqlSelectAppsWithParked;
    static const char *const sqlSelectMinEndApp;
    static const char *const sqlSelectAskedAppAlertIds;
    static const char *const sqlSelectEndedApps;
    static const char *const sqlSelectAppIdByPath;
    static const char *const sqlSelectNoSnapshotAppPaths;
    static const char *const sqlSelectAppFile;
    static const char *const sqlSelectAppFilePaths;
    static const char *const sqlSelectPublisherAppFiles;
    static const char *const sqlSelectMaskAppFiles;
    static const char *const sqlUpsertApp;
    static const char *const sqlUpdateApp;
    static const char *const sqlUpdateAppName;
    static const char *const sqlUpsertAppFile;
    static const char *const sqlDeleteAppFile;
    static const char *const sqlDeleteOtherAppFiles;
    static const char *const sqlDeleteAppFiles;
    static const char *const sqlDeleteApp;
    static const char *const sqlInsertAppRule;
    static const char *const sqlDeleteAppRules;
    static const char *const sqlInsertAppAlert;
    static const char *const sqlResetAppAlertFile;
    static const char *const sqlDeleteAppAlert;
    static const char *const sqlSelectAppAlertIds;
    static const char *const sqlDeleteAppAlerts;
    static const char *const sqlResetAppTrustPublisher;
    static const char *const sqlUpdateAppBlocked;
    static const char *const sqlUpdateAppTimer;
    static const char *const sqlUpdateAppGroups;
    static const char *const sqlUpdateAppProxy;
    static const char *const sqlUpdateAppBind;

    /* By the columns of APP_FILE_FIELDS */
    static void fillAppFileSnapshot(AppFileSnapshot &snapshot, const SqliteStmt &stmt, int column);

    /* Of sqlUpsertAppFile */
    static QVariantList appFileVars(
            qint64 appId, const QString &normPath, const AppFileSnapshot &snapshot);
};

#endif // CONFAPPSQL_H
