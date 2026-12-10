#include "confappmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfoutil.h>
#include <conf/app.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <log/logentryapp.h>
#include <log/logmanager.h>
#include <manager/envmanager.h>
#include <util/conf/confbuffer.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/variantutil.h>

#include "confmanager.h"
#include "firewallconf.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("confApp");

inline constexpr int APP_END_TIMER_INTERVAL_MIN = 100;
inline constexpr int APP_END_TIMER_INTERVAL_MAX = 24 * 60 * 60 * 1000; // 1 day

inline constexpr char windowsPublisherSigner[] =
        "CN=Microsoft Windows, O=Microsoft Corporation, C=US";
inline constexpr char windowsPublisherName[] = "Microsoft Windows";

inline constexpr const char *appBackupColumns[] = { "origin_path", "path", "name", "notes",
    "is_wildcard", "apply_parent", "apply_child", "apply_spec_child", "kill_child", "block_inbound",
    "block_outbound", "lan_only", "parked", "log_stat", "log_allowed_conn", "log_blocked_conn",
    "blocked", "ask", "kill_process", "check_file_changes", "file_version", "file_signer",
    "file_hash", "end_action", "end_time", "creat_time" };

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
    const QString sql = "INSERT INTO publisher(signer, name, subject)"
                        "  SELECT signer, name, subject FROM "
            + SqliteDb::entityName(schemaName, "publisher")
            + " bp WHERE NOT EXISTS (SELECT 1 FROM publisher WHERE signer = bp.signer);";

    return DbQuery(sqliteDb).sql(sql).executeOk();
}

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
    "    t.accept_zones,"                                                                          \
    "    t.reject_zones,"                                                                          \
    "    t.filters_text,"                                                                          \
    "    t.publisher_id,"                                                                          \
    "    t.check_file_changes,"                                                                    \
    "    t.file_version,"                                                                          \
    "    t.file_signer,"                                                                           \
    "    t.file_hash,"                                                                             \
    "    (SELECT group_concat(r.rule_id ORDER BY r.order_index)"                                   \
    "      FROM app_rule r WHERE r.app_id = t.app_id) AS rule_ids,"                                \
    "    t.end_action,"                                                                            \
    "    t.end_time,"                                                                              \
    "    (alert.app_id IS NOT NULL) as alerted"

const char *const sqlSelectAppById = "SELECT" SELECT_APP_FIELDS "  FROM app t"
                                     "    LEFT JOIN app_alert alert ON alert.app_id = t.app_id"
                                     "    WHERE t.app_id = ?1;";

const char *const sqlSelectApps = "SELECT" SELECT_APP_FIELDS "  FROM app t"
                                  "    LEFT JOIN app_alert alert ON alert.app_id = t.app_id"
                                  "  ORDER BY t.is_wildcard, t.path;";

const char *const sqlSelectAppsToPurge = "SELECT app_id, path FROM app"
                                         "  WHERE is_wildcard = 0 AND parked = 0;";

const char *const sqlSelectAppsWithParked = "SELECT app_id, path FROM app"
                                            "  WHERE is_wildcard = 0;";

const char *const sqlSelectMinEndApp = "SELECT MIN(end_time) FROM app"
                                       "  WHERE end_time != 0;";

const char *const sqlSelectMaxAlertAppId = "SELECT MAX(app_id) FROM app_alert;";

const char *const sqlSelectEndedApps = "SELECT" SELECT_APP_FIELDS "  FROM app t"
                                       "    LEFT JOIN app_alert alert ON alert.app_id = t.app_id"
                                       "  WHERE end_time <= ?1;";

const char *const sqlSelectAppIdByPath = "SELECT app_id FROM app WHERE path = ?1;";

const char *const sqlSelectAppPathById = "SELECT path FROM app WHERE app_id = ?1;";

const char *const sqlSelectCheckFileAppPaths =
        "SELECT path,"
        "    (file_version IS NOT NULL OR file_signer IS NOT NULL OR file_hash IS NOT NULL)"
        "  FROM app WHERE is_wildcard = 0 AND check_file_changes = 1;";

const char *const sqlSelectPublishers =
        "SELECT publisher_id, signer, name, subject FROM publisher ORDER BY name, signer;";

const char *const sqlSelectPublisherIdBySigner =
        "SELECT publisher_id FROM publisher WHERE signer = ?1;";

const char *const sqlSelectPublisherNameById =
        "SELECT name FROM publisher WHERE publisher_id = ?1;";

// The update of nothing returns the existing signer's id
const char *const sqlInsertPublisher = "INSERT INTO publisher(signer, name, subject)"
                                       "  VALUES(?1, ?2, ?3) ON CONFLICT(signer)"
                                       "  DO UPDATE SET signer = excluded.signer"
                                       "  RETURNING publisher_id;";

const char *const sqlDeleteUnusedPublisher =
        "DELETE FROM publisher WHERE publisher_id = ?1"
        "  AND NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = ?1);";

const char *const sqlSelectPublisherAppIds =
        "SELECT app_id FROM app WHERE publisher_id = ?1 AND path IS NULL;";

const char *const sqlUpsertApp = "INSERT INTO app(origin_path, path,"
                                 "    icon_path, name, notes, is_wildcard,"
                                 "    apply_parent, apply_child, apply_spec_child, kill_child,"
                                 "    block_inbound, block_outbound, lan_only, parked, log_stat,"
                                 "    log_allowed_conn, log_blocked_conn, blocked, ask,"
                                 "    kill_process, groups_mask, in_limit_enabled,"
                                 "    out_limit_enabled, in_limit_id, out_limit_id,"
                                 "    accept_zones, reject_zones, filters_text, publisher_id,"
                                 "    check_file_changes, file_version, file_signer, file_hash,"
                                 "    end_action, end_time, creat_time)"
                                 "  VALUES(?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13,"
                                 "    ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25,"
                                 "    ?26, ?27, ?28, ?29, ?30, ?31, ?32, ?33, ?34, ?35, ?36, ?37)"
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
                                 "    in_limit_id = ?25, out_limit_id = ?26,"
                                 "    accept_zones = ?27, reject_zones = ?28,"
                                 "    filters_text = ?29, publisher_id = ?30,"
                                 "    check_file_changes = ?31, file_version = ?32,"
                                 "    file_signer = ?33, file_hash = ?34,"
                                 "    end_action = ?35, end_time = ?36"
                                 "  RETURNING app_id;";

const char *const sqlUpdateApp = "UPDATE app"
                                 "  SET origin_path = ?2, path = ?3,"
                                 "    icon_path = ?4, name = ?5, notes = ?6, is_wildcard = ?7,"
                                 "    apply_parent = ?8, apply_child = ?9, apply_spec_child = ?10,"
                                 "    kill_child = ?11, block_inbound = ?12, block_outbound = ?13,"
                                 "    lan_only = ?14, parked = ?15,"
                                 "    log_stat = ?16, log_allowed_conn = ?17,"
                                 "    log_blocked_conn = ?18, blocked = ?19, ask = ?20,"
                                 "    kill_process = ?21, groups_mask = ?22,"
                                 "    in_limit_enabled = ?23, out_limit_enabled = ?24,"
                                 "    in_limit_id = ?25, out_limit_id = ?26,"
                                 "    accept_zones = ?27, reject_zones = ?28,"
                                 "    filters_text = ?29, publisher_id = ?30,"
                                 "    check_file_changes = ?31, file_version = ?32,"
                                 "    file_signer = ?33, file_hash = ?34,"
                                 "    end_action = ?35, end_time = ?36"
                                 "  WHERE app_id = ?1"
                                 "  RETURNING app_id;";

const char *const sqlUpdateAppName = "UPDATE app SET name = ?2 WHERE app_id = ?1;";

const char *const sqlUpdateAppFileSnapshot =
        "UPDATE app SET file_version = ?2, file_signer = ?3, file_hash = ?4 WHERE app_id = ?1;";

const char *const sqlDeleteApp = "DELETE FROM app WHERE app_id = ?1 RETURNING is_wildcard, path;";

const char *const sqlInsertAppRule = "INSERT INTO app_rule(app_id, rule_id, order_index)"
                                     "  VALUES(?1, ?2, ?3);";

const char *const sqlDeleteAppRules = "DELETE FROM app_rule WHERE app_id = ?1;";

const char *const sqlInsertAppAlert = "INSERT OR IGNORE INTO app_alert(app_id)"
                                      "  SELECT app_id FROM app WHERE app_id = ?1;";

const char *const sqlDeleteAppAlert = "DELETE FROM app_alert WHERE app_id = ?1;";

const char *const sqlSelectAppAlertIds = "SELECT app_id FROM app_alert"
                                         "  ORDER BY app_id DESC;";

const char *const sqlDeleteAppAlerts = "DELETE FROM app_alert;";

const char *const sqlUpdateAppBlocked = "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4"
                                        "  WHERE app_id = ?1;";

const char *const sqlUpdateAppTimer = "UPDATE app SET blocked = ?2, ask = ?3, kill_process = ?4,"
                                      "    end_action = ?5, end_time = ?6"
                                      "  WHERE app_id = ?1;";

using AppsMap = QHash<qint64, QString>;
using AppIdsArray = QVector<qint64>;

quint32 obsoleteAppsDriveMask()
{
    if (!ini().progPurgeOnMounted())
        return -1;

    return FileUtil::mountedDriveMask(FileUtil::driveMask());
}

}

ConfAppManager::ConfAppManager(QObject *parent) : ConfManagerBase(parent)
{
    connect(&m_appAlertedTimer, &QTimer::timeout, this, [&] { emit appAlerted(m_alerted); });
    connect(&m_appsChangedTimer, &QTimer::timeout, this, &ConfAppManager::appsChanged);
    connect(&m_appUpdatedTimer, &QTimer::timeout, this, &ConfAppManager::appUpdated);

    m_appEndTimer.setSingleShot(true);
    connect(&m_appEndTimer, &QTimer::timeout, this, &ConfAppManager::updateAppEndTimes);
}

void ConfAppManager::setUp()
{
    setupConfManager();
    setupAppEndTimer();

    checkAppAlerted();
}

void ConfAppManager::setupConfManager()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(
            confManager, &ConfManager::confChanged, this,
            [&](bool /*onlyFlags*/, uint editedFlags) {
                if ((editedFlags & FirewallConf::AutoLearnOff) != 0
                        && ini().progRemoveLearntApps()) {
                    deleteAlertedApps();
                }
            },
            Qt::QueuedConnection);

    connect(confManager, &ConfManager::imported, this, [&] {
        updateAppEndTimer();

        emitAppAlerted(getAlertAppId() != 0);
    });

    m_allowWindowsPublisher = ini().progAllowWindowsPublisher();

    connect(confManager, &ConfManager::iniChanged, this, &ConfAppManager::setupByConfIni);
}

void ConfAppManager::setupByConfIni()
{
    const bool allow = ini().progAllowWindowsPublisher();
    if (m_allowWindowsPublisher == allow)
        return;

    m_allowWindowsPublisher = allow;

    if (allow) {
        Publisher publisher;
        publisher.signer = windowsPublisherSigner;
        publisher.name = windowsPublisherName;

        addPublisherApp(publisher);
    } else {
        deletePublisherApps(windowsPublisherSigner);
    }
}

bool ConfAppManager::addPublisherApp(Publisher &publisher)
{
    if (!addPublisher(publisher))
        return false;

    if (!appIdsBySql(sqlSelectPublisherAppIds, { publisher.publisherId }).isEmpty())
        return true;

    App app;
    app.publisherId = publisher.publisherId;
    app.appName = publisher.name;
    app.setAction(App::ActionAllow);

    return addOrUpdateApp(app);
}

bool ConfAppManager::deletePublisherApps(const QString &signer)
{
    const quint16 publisherId = publisherIdBySigner(signer);
    if (publisherId == 0)
        return true;

    if (!deleteApps(appIdsBySql(sqlSelectPublisherAppIds, { publisherId })))
        return false;

    return deletePublisher(publisherId);
}

void ConfAppManager::setupAppEndTimer()
{
    connect(logManager(), &LogManager::systemTimeChanged, this, &ConfAppManager::updateAppEndTimer);

    updateAppEndTimer();
}

void ConfAppManager::updateAppEndTimer()
{
    m_appEndTimer.stop();

    const qint64 endTimeMsecs = DbQuery(sqliteDb()).sql(sqlSelectMinEndApp).execute().toLongLong();
    if (endTimeMsecs == 0)
        return;

    const qint64 currentMsecs = QDateTime::currentMSecsSinceEpoch();
    const qint64 deltaMsecs = endTimeMsecs - currentMsecs;
    const int interval = qBound(
            qint64(APP_END_TIMER_INTERVAL_MIN), deltaMsecs, qint64(APP_END_TIMER_INTERVAL_MAX));

    m_appEndTimer.start(interval);
}

void ConfAppManager::checkAppAlerted()
{
    if (getAlertAppId() != 0) {
        emitAppAlerted();
    }
}

bool ConfAppManager::addApp(App &app)
{
    app.appId = appIdByPath(app.appOriginPath, app.appPath);

    if (app.isValid())
        return false; // already exists

    app.appName = appInfoCache()->appName(app.appPath);

    const bool ok = addOrUpdateApp(app);

    if (ok && app.alerted) {
        emitAppAlerted();
    }

    return ok;
}

void ConfAppManager::beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok)
{
    const QVariantList vars = {
        app.appId,
        app.appOriginPath,
        DbVar::nullable(app.appPath),
        DbVar::nullable(app.iconPath),
        app.appName,
        app.notes,
        app.isWildcard,
        app.applyParent,
        app.applyChild,
        app.applySpecChild,
        app.killChild,
        app.blockInbound,
        app.blockOutbound,
        app.lanOnly,
        app.parked,
        app.logStat,
        app.logAllowedConn,
        app.logBlockedConn,
        app.blocked,
        app.ask,
        app.killProcess,
        app.groups,
        app.inLimitEnabled,
        app.outLimitEnabled,
        DbVar::nullable(app.speedLimits.in_limit_id),
        DbVar::nullable(app.speedLimits.out_limit_id),
        app.zones.accept_mask,
        app.zones.reject_mask,
        DbVar::nullable(app.filtersText),
        DbVar::nullable(app.publisherId),
        app.checkFileChanges,
        DbVar::nullable(app.fileSnapshot.version),
        DbVar::nullable(app.fileSnapshot.signer),
        DbVar::nullable(app.fileSnapshot.hash),
        app.scheduleAction,
        DbVar::nullable(app.scheduleTime),
        DbVar::nullable(DateUtil::now(), onlyUpdate),
    };

    const char *sql = onlyUpdate ? sqlUpdateApp : sqlUpsertApp;
    const auto appIdVar = DbQuery(sqliteDb(), &ok).sql(sql).vars(vars).execute();

    if (!onlyUpdate) {
        app.appId = appIdVar.toLongLong();
    }
}

void ConfAppManager::endAddOrUpdateApp(const App &app, bool onlyUpdate)
{
    if (!app.scheduleTime.isNull()) {
        updateAppEndTimer();
    }

    if (onlyUpdate) {
        emitAppUpdated();
    } else {
        emitAppsChanged();
    }

    updateDriverUpdateAppConf(app);

    emit appsDriverUpdated({ app.appId });
}

void ConfAppManager::emitAppAlerted(bool alerted)
{
    m_alerted = alerted;

    m_appAlertedTimer.startTrigger();
}

void ConfAppManager::emitAppsChanged()
{
    m_appsChangedTimer.startTrigger();
}

void ConfAppManager::emitAppUpdated()
{
    m_appUpdatedTimer.startTrigger();
}

void ConfAppManager::logApp(const LogEntryApp &logEntry)
{
    App app;
    app.blocked = logEntry.blocked();
    app.alerted = logEntry.alerted();
    app.appOriginPath = FileUtil::realPath(logEntry.path());
    app.scheduleAction = App::ActionRemove; // default action for alert

    addApp(app);
}

App ConfAppManager::appById(qint64 appId)
{
    App app;
    loadAppById(app, appId);
    return app;
}

App ConfAppManager::appByPath(const QString &appPath)
{
    QString normPath;
    const qint64 appId = appIdByPath(appPath, normPath);

    App app;
    if (!loadAppById(app, appId)) {
        app.appOriginPath = appPath;
        app.appPath = normPath;

        app.isWildcard = ConfUtil::hasWildcard(appPath);
    }
    return app;
}

App ConfAppManager::appByIdOrPath(qint64 appId, const QString &appPath)
{
    if (appId > 0) {
        const App app = appById(appId);
        if (app.isValid())
            return app;
    }

    return appByPath(appPath);
}

qint64 ConfAppManager::appIdByPath(const QString &appOriginPath, QString &normPath)
{
    normPath = FileUtil::normalizePath(appOriginPath);

    return DbQuery(sqliteDb()).sql(sqlSelectAppIdByPath).vars({ normPath }).execute().toLongLong();
}

QHash<QString, bool> ConfAppManager::checkFileAppPaths()
{
    QHash<QString, bool> appPaths;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectCheckFileAppPaths).prepare(stmt))
        return appPaths;

    while (stmt.step() == SqliteStmt::StepRow) {
        appPaths.insert(stmt.columnText(0), stmt.columnBool(1));
    }

    return appPaths;
}

QVector<Publisher> ConfAppManager::publishers()
{
    QVector<Publisher> list;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectPublishers).prepare(stmt))
        return list;

    while (stmt.step() == SqliteStmt::StepRow) {
        Publisher publisher;
        publisher.publisherId = stmt.columnUInt(0);
        publisher.signer = stmt.columnText(1);
        publisher.name = stmt.columnText(2);
        publisher.subject = stmt.columnText(3);

        list.append(publisher);
    }

    return list;
}

quint16 ConfAppManager::publisherIdBySigner(const QString &signer)
{
    const auto it = m_publisherIdsCache.constFind(signer);
    if (it != m_publisherIdsCache.constEnd()) {
        return it.value();
    }

    const quint16 publisherId = DbQuery(sqliteDb())
                                        .sql(sqlSelectPublisherIdBySigner)
                                        .vars({ signer })
                                        .execute()
                                        .toUInt();

    m_publisherIdsCache.insert(signer, publisherId);

    return publisherId;
}

QString ConfAppManager::publisherNameById(quint16 publisherId)
{
    if (publisherId == 0)
        return {};

    const auto it = m_publisherNamesCache.constFind(publisherId);
    if (it != m_publisherNamesCache.constEnd()) {
        return it.value();
    }

    const QString name = DbQuery(sqliteDb())
                                 .sql(sqlSelectPublisherNameById)
                                 .vars({ publisherId })
                                 .execute()
                                 .toString();

    m_publisherNamesCache.insert(publisherId, name);

    return name;
}

bool ConfAppManager::addPublisher(Publisher &publisher)
{
    const QVariantList vars = {
        publisher.signer,
        publisher.name,
        DbVar::nullable(publisher.subject),
    };

    publisher.publisherId =
            DbQuery(sqliteDb()).sql(sqlInsertPublisher).vars(vars).execute().toUInt();

    if (!publisher.isValid())
        return false;

    m_publisherIdsCache.insert(publisher.signer, publisher.publisherId);

    return true;
}

bool ConfAppManager::deletePublisher(quint16 publisherId)
{
    m_publisherIdsCache.removeIf(
            [&](QHash<QString, quint16>::iterator it) { return it.value() == publisherId; });
    m_publisherNamesCache.remove(publisherId);

    return DbQuery(sqliteDb()).sql(sqlDeleteUnusedPublisher).vars({ publisherId }).executeOk();
}

bool ConfAppManager::addOrUpdateAppPath(const QString &appOriginPath, App::Action action)
{
    App app;
    app.isWildcard = ConfUtil::hasWildcard(appOriginPath);
    app.setAction(action);
    app.appOriginPath = appOriginPath;

    bool ok = addApp(app);

    if (!ok && app.isValid()) {
        ok = updateAppsBlocked({ app.appId }, action);
    }

    return ok;
}

bool ConfAppManager::addOrUpdateApp(App &app, bool onlyUpdate)
{
    const QString oldAppPath = appPathById(app.appId);

    const qint64 publisherAppId = checkPublisherApp(app, oldAppPath);
    if (publisherAppId != 0) {
        return replaceByPublisherApp(app, publisherAppId);
    }

    bool ok = false;

    beginWriteTransaction();

    beginAddOrUpdateApp(app, onlyUpdate, ok);

    if (ok) {
        // Alert
        const char *sql = (app.alerted && !onlyUpdate) ? sqlInsertAppAlert : sqlDeleteAppAlert;

        DbQuery(sqliteDb()).sql(sql).vars({ app.appId }).executeOk();

        // Rules
        saveRuleSetIds(sqlDeleteAppRules, sqlInsertAppRule, app.appId, app.ruleSet);
    }

    endTransaction(ok);

    if (ok) {
        endAddOrUpdateApp(app, onlyUpdate);
    }

    return ok;
}

qint64 ConfAppManager::checkPublisherApp(App &app, const QString &oldAppPath)
{
    // A publisher's Program without a path lists all the publisher's files
    if (app.publisherId == 0 || !app.appOriginPath.isEmpty())
        return 0;

    app.isWildcard = true;

    // The publisher's Program without a path is edited as is
    if (app.isValid() && oldAppPath.isEmpty())
        return 0;

    // The publisher has one such Program
    const auto appIdList = appIdsBySql(sqlSelectPublisherAppIds, { app.publisherId });

    return appIdList.value(0);
}

bool ConfAppManager::replaceByPublisherApp(App &app, qint64 publisherAppId)
{
    if (!updateAppsBlocked({ publisherAppId }, app.action()))
        return false;

    if (app.isValid() && !deleteApps({ app.appId }))
        return false;

    app.appId = publisherAppId;

    return true;
}

QString ConfAppManager::appPathById(qint64 appId)
{
    if (appId == 0)
        return {};

    return DbQuery(sqliteDb()).sql(sqlSelectAppPathById).vars({ appId }).execute().toString();
}

bool ConfAppManager::updateApp(App &app)
{
    return addOrUpdateApp(app, /*onlyUpdate=*/true);
}

bool ConfAppManager::updateAppName(qint64 appId, const QString &appName)
{
    if (!executeWrite(sqlUpdateAppName, { appId, appName }))
        return false;

    emitAppUpdated();

    return true;
}

bool ConfAppManager::updateAppFileSnapshot(const App &app)
{
    const AppFileSnapshot &snapshot = app.fileSnapshot;

    if (!executeWrite(sqlUpdateAppFileSnapshot,
                { app.appId, DbVar::nullable(snapshot.version), DbVar::nullable(snapshot.signer),
                        DbVar::nullable(snapshot.hash) }))
        return false;

    endAddOrUpdateApp(app, /*onlyUpdate=*/true);

    return true;
}

bool ConfAppManager::deleteApps(const QVector<qint64> &appIdList)
{
    bool ok = true;
    bool isWildcard = false;

    for (const qint64 appId : appIdList) {
        if (!deleteApp(appId, isWildcard)) {
            ok = false;
            break;
        }
    }

    if (isWildcard) {
        updateDriverConf();
    }

    return ok;
}

bool ConfAppManager::addAlertedApp(qint64 appId)
{
    const bool ok = DbQuery(sqliteDb()).sql(sqlInsertAppAlert).vars({ appId }).executeOk();

    // The already alerted or deleted app isn't alerted again
    if (!ok || sqliteDb()->changes() == 0)
        return ok;

    emitAppAlerted();

    // Its next process is asked at once, not after its file's check
    return updateDriverUpdateAppConf(appById(appId));
}

bool ConfAppManager::deleteAlertedApps()
{
    const auto appIdList = alertedAppIds();
    if (appIdList.isEmpty())
        return true;

    if (!deleteApps(appIdList))
        return false;

    emitAppAlerted(/*alerted=*/false);

    return true;
}

bool ConfAppManager::clearAlerts()
{
    const auto appIdList = alertedAppIds();

    const bool ok = DbQuery(sqliteDb()).sql(sqlDeleteAppAlerts).executeOk();

    if (ok) {
        // Reset the driver's alerted flags
        updateDriverApps(appIdList);

        emitAppUpdated();
    }

    return ok;
}

bool ConfAppManager::deleteApp(qint64 appId, bool &isWildcard)
{
    bool ok = false;

    beginWriteTransaction();

    const QVariantList vars = { appId };

    const auto resList = DbQuery(sqliteDb(), &ok).sql(sqlDeleteApp).vars(vars).execute(2).toList();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppAlert).vars(vars).executeOk();
    }

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppRules).vars(vars).executeOk();
    }

    endTransaction(ok);

    if (ok && !resList.isEmpty()) {
        const bool appIsWildcard = resList.at(0).toBool();
        const QString appPath = resList.at(1).toString();

        // The driver keeps the path listed by a wildcard app: update the full config
        if (appIsWildcard || !updateDriverDeleteApp(appPath)) {
            isWildcard = true;
        }

        emitAppsChanged();

        emit appDeleted(appId);
    }

    return ok;
}

bool ConfAppManager::purgeApps()
{
    const auto appIdList = collectObsoleteApps();
    if (appIdList.isEmpty())
        return true;

    // Delete obsolete apps
    return deleteApps(appIdList);
}

bool ConfAppManager::updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action)
{
    bool ok = true;
    bool isWildcard = (appIdList.size() > 7);

    for (const qint64 appId : appIdList) {
        if (!updateAppBlocked(appId, action, isWildcard)) {
            ok = false;
            break;
        }
    }

    if (isWildcard) {
        updateDriverConf();
    }

    emit appsDriverUpdated(appIdList);

    return ok;
}

bool ConfAppManager::updateAppsTimer(const QVector<qint64> &appIdList, int minutes)
{
    bool ok = true;
    bool isWildcard = false;

    const auto scheduleTime = (minutes > 0) ? DateUtil::now().addSecs(minutes * 60) : QDateTime();

    for (const qint64 appId : appIdList) {
        if (!updateAppTimer(appId, scheduleTime, isWildcard)) {
            ok = false;
            break;
        }
    }

    updateAppEndTimer();

    if (isWildcard) {
        updateDriverConf();
    }

    emit appsDriverUpdated(appIdList);

    return ok;
}

bool ConfAppManager::updateAppBlocked(qint64 appId, App::Action action, bool &isWildcard)
{
    App app;
    if (!loadAppById(app, appId))
        return false;

    if (!checkAppBlockedChanged(app, action))
        return true;

    if (!saveAppBlocked(app))
        return false;

    updateDriverUpdateAppOrConf(app, isWildcard);

    return true;
}

bool ConfAppManager::checkAppBlockedChanged(App &app, App::Action action)
{
    const bool wasAlerted = app.alerted;
    app.alerted = false;

    if (!wasAlerted) {
        if (app.action() == action)
            return false;
    }

    app.setAction(action);

    return true;
}

bool ConfAppManager::updateAppTimer(qint64 appId, QDateTime scheduleTime, bool &isWildcard)
{
    App app;
    if (!loadAppById(app, appId))
        return false;

    const bool timerDisabled = scheduleTime.isNull();

    app.alerted = false;
    app.setAction(timerDisabled ? App::ActionBlock : App::ActionAllow);
    app.scheduleAction = timerDisabled ? App::ActionAllow : App::ActionBlock;
    app.scheduleTime = scheduleTime;

    if (!saveAppTimer(app))
        return false;

    updateDriverUpdateAppOrConf(app, isWildcard);

    return true;
}

QVector<qint64> ConfAppManager::alertedAppIds()
{
    return appIdsBySql(sqlSelectAppAlertIds);
}

QVector<qint64> ConfAppManager::appIdsBySql(const char *sql, const QVariantList &vars)
{
    QVector<qint64> appIdList;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepare(stmt))
        return appIdList;

    while (stmt.step() == SqliteStmt::StepRow) {
        const qint64 appId = stmt.columnInt64(0);
        appIdList.append(appId);
    }

    return appIdList;
}

QVector<qint64> ConfAppManager::collectObsoleteApps(bool withParked)
{
    QVector<qint64> appIdList;

    const char *sql = withParked ? sqlSelectAppsWithParked : sqlSelectAppsToPurge;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).prepare(stmt))
        return {};

    const quint32 driveMask = obsoleteAppsDriveMask();

    while (stmt.step() == SqliteStmt::StepRow) {
        const QString appPath = stmt.columnText(1);

        const quint32 mask = FileUtil::driveMaskByPath(appPath);
        if ((mask & driveMask) == 0)
            continue; // skip non-path or not-mounted

        if (!AppInfoUtil::fileExists(appPath)) {
            const qint64 appId = stmt.columnInt64(0);
            appIdList.append(appId);

            qCInfo(LC) << "Obsolete app:" << appId << appPath;
        }
    }

    return appIdList;
}

bool ConfAppManager::walkApps(const std::function<walkAppsCallback> &func) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectApps).prepare(stmt))
        return false;

    while (stmt.step() == SqliteStmt::StepRow) {
        App app;
        fillApp(app, stmt);

        if (!func(app))
            return false;
    }

    return true;
}

bool ConfAppManager::saveAppBlocked(const App &app)
{
    bool ok = true;

    beginWriteTransaction();

    const QVariantList vars = { app.appId, app.blocked, app.ask, app.killProcess };

    DbQuery(sqliteDb(), &ok).sql(sqlUpdateAppBlocked).vars(vars).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppAlert).vars({ app.appId }).executeOk();
    }

    endTransaction(ok);

    if (ok) {
        emitAppUpdated();
    }

    return ok;
}

bool ConfAppManager::saveAppTimer(const App &app)
{
    bool ok = true;

    const QVariantList vars = {
        app.appId,
        app.blocked,
        app.ask,
        app.killProcess,
        app.scheduleAction,
        DbVar::nullable(app.scheduleTime),
    };

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok).sql(sqlUpdateAppTimer).vars(vars).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppAlert).vars({ app.appId }).executeOk();
    }

    endTransaction(ok);

    if (ok) {
        emitAppUpdated();
    }

    return ok;
}

void ConfAppManager::updateAppEndTimes()
{
    QVector<qint64> appIdListToRemove;

    SqliteStmt stmt;
    if (!stmt.prepare(sqliteDb(), sqlSelectEndedApps))
        return;

    stmt.bindDateTime(1, DateUtil::now());

    while (stmt.step() == SqliteStmt::StepRow) {
        App app;
        fillApp(app, stmt);

        if (app.scheduleAction == App::ActionRemove) {
            appIdListToRemove.append(app.appId);
        } else {
            app.setAction(App::Action(app.scheduleAction));
            app.scheduleTime = {};

            updateApp(app);
        }
    }

    if (!appIdListToRemove.isEmpty()) {
        deleteApps(appIdListToRemove);
    }

    updateAppEndTimer();
}

qint64 ConfAppManager::getAlertAppId()
{
    return DbQuery(sqliteDb()).sql(sqlSelectMaxAlertAppId).execute().toLongLong();
}

bool ConfAppManager::importAppsBackup(const QString &path)
{
    const auto backupFilePath =
            FileUtil::pathSlash(path) + FileUtil::fileName(sqliteDb()->filePath());

    const QLatin1String schemaName("backup");

    if (!sqliteDb()->attach(schemaName, backupFilePath)) {
        qCWarning(LC) << "Open backup error:" << sqliteDb()->errorMessage() << backupFilePath;
        return false;
    }

    const QString schemaApp = SqliteDb::entityName(schemaName, "app");

    const QStringList backupColumns = sqliteDb()->columnNames("app", schemaName);
    const bool hasPublishers = backupColumns.contains(QLatin1String("publisher_id"));

    const AppBackupColumns columns = selectAppBackupColumns(backupColumns, schemaName);

    const QString sql = "INSERT INTO app(" + columns.names.join(", ") + ") SELECT "
            + columns.values.join(", ") + " FROM " + schemaApp
            + " ba WHERE NOT EXISTS (SELECT 1 FROM app WHERE path = ba.path);";

    beginWriteTransaction();

    const qint64 oldMaxAppId =
            DbQuery(sqliteDb()).sql("SELECT MAX(app_id) FROM app;").execute().toLongLong();

    // Import publishers
    bool ok = !hasPublishers || importPublishersBackup(sqliteDb(), schemaName);

    // Import apps
    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sql).executeOk();
    }

    // Add alerts
    if (ok) {
        DbQuery(sqliteDb(), &ok)
                .sql("INSERT INTO app_alert(app_id) SELECT app_id FROM app WHERE app_id > ?1;")
                .vars({ oldMaxAppId })
                .executeOk();
    }

    endTransaction(ok);

    if (!ok) {
        qCWarning(LC) << "Import apps backup error:" << sqliteDb()->errorMessage();
    }

    sqliteDb()->detach(schemaName);

    if (ok) {
        // The imported signers may be cached as unknown
        m_publisherIdsCache.clear();

        emitAppsChanged();
    }

    return ok;
}

bool ConfAppManager::updateDriverConf(bool onlyFlags)
{
    ConfBuffer confBuf;

    const auto &conf = Fort::conf();
    const ConfDriverState state = Fort::confManager()->driverConfState();

    const bool ok = onlyFlags ? (confBuf.writeFlags(conf, state), true)
                              : Fort::confManager()->writeConfBuffer(confBuf, [&] {
                                    return confBuf.writeConf(conf, this, envManager(), state);
                                });

    if (!ok) {
        qCWarning(LC) << "Driver config error:" << confBuf.errorMessage();
        return false;
    }

    auto driverManager = Fort::driverManager();

    if (!driverManager->writeConf(confBuf.buffer(), onlyFlags)) {
        qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();
        return false;
    }

    return true;
}

bool ConfAppManager::loadAppById(App &app, qint64 appId)
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectAppById).vars({ appId }).prepareRow(stmt))
        return false;

    fillApp(app, stmt);

    return true;
}

void ConfAppManager::fillApp(App &app, const SqliteStmt &stmt)
{
    app.appId = stmt.columnInt64(0);
    app.appOriginPath = stmt.columnText(1);
    app.appPath = stmt.columnText(2);
    app.iconPath = stmt.columnText(3);
    app.appName = stmt.columnText(4);
    app.notes = stmt.columnText(5);
    app.isWildcard = stmt.columnBool(6);
    app.applyParent = stmt.columnBool(7);
    app.applyChild = stmt.columnBool(8);
    app.applySpecChild = stmt.columnBool(9);
    app.killChild = stmt.columnBool(10);
    app.blockInbound = stmt.columnBool(11);
    app.blockOutbound = stmt.columnBool(12);
    app.lanOnly = stmt.columnBool(13);
    app.parked = stmt.columnBool(14);
    app.logStat = stmt.columnBool(15);
    app.logAllowedConn = stmt.columnBool(16);
    app.logBlockedConn = stmt.columnBool(17);
    app.blocked = stmt.columnBool(18);
    app.ask = stmt.columnBool(19);
    app.killProcess = stmt.columnBool(20);
    app.groups = stmt.columnUInt(21);
    app.inLimitEnabled = stmt.columnBool(22);
    app.outLimitEnabled = stmt.columnBool(23);
    app.speedLimits.in_limit_id = stmt.columnUInt(24);
    app.speedLimits.out_limit_id = stmt.columnUInt(25);
    app.zones.accept_mask = stmt.columnUInt(26);
    app.zones.reject_mask = stmt.columnUInt(27);
    app.filtersText = stmt.columnText(28);
    app.publisherId = stmt.columnUInt(29);
    app.checkFileChanges = stmt.columnBool(30);
    app.fileSnapshot.version = stmt.columnText(31);
    app.fileSnapshot.signer = stmt.columnText(32);
    app.fileSnapshot.hash = stmt.columnBlob(33);
    app.ruleSet = ConfUtil::parseRuleSetIds(stmt.columnText(34));
    app.scheduleAction = stmt.columnInt(35);
    app.scheduleTime = stmt.columnDateTime(36);
    app.alerted = stmt.columnBool(37);
}

bool ConfAppManager::updateDriverDeleteApp(const QString &appPath)
{
    App app;
    app.appPath = appPath;

    return updateDriverUpdateApp(app, /*remove=*/true);
}

bool ConfAppManager::updateDriverUpdateApp(const App &app, bool remove)
{
    ConfBuffer confBuf;

    const bool ok = Fort::confManager()->writeConfBuffer(
            confBuf, [&] { return confBuf.writeAppEntry(app); });

    if (!ok) {
        qCWarning(LC) << "Driver config error:" << confBuf.errorMessage();
        return false;
    }

    auto driverManager = Fort::driverManager();

    if (!driverManager->writeApp(confBuf.buffer(), remove)) {
        if (driverManager->isDeviceError()) {
            qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();
        }
        return false;
    }

    return true;
}

bool ConfAppManager::updateDriverUpdateAppConf(const App &app)
{
    return app.isWildcard ? updateDriverConf() : updateDriverUpdateApp(app);
}

void ConfAppManager::updateDriverUpdateAppOrConf(const App &app, bool &isWildcard)
{
    // The wildcard app is updated by the full config later
    if (isWildcard || app.isWildcard) {
        isWildcard = true;
    } else {
        updateDriverUpdateApp(app);
    }
}

void ConfAppManager::updateDriverApps(const QVector<qint64> &appIdList)
{
    bool isWildcard = (appIdList.size() > 7);

    for (const qint64 appId : appIdList) {
        if (isWildcard)
            break;

        App app;
        if (loadAppById(app, appId)) {
            updateDriverUpdateAppOrConf(app, isWildcard);
        }
    }

    if (isWildcard) {
        updateDriverConf();
    }
}
