#include "confappmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbutil.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfoutil.h>
#include <conf/app.h>
#include <conf/group.h>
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
#include <util/stringutil.h>
#include <util/variantutil.h>

#include "appfilepurge.h"
#include "confappbackup.h"
#include "confappsql.h"
#include "confmanager.h"
#include "confproxymanager.h"
#include "confpublishermanager.h"
#include "firewallconf.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("confApp");

// The masks' deleted files, whose highest versions are kept
inline constexpr int APP_FILE_MISSING_MAX_COUNT = 1000;

inline constexpr int APP_END_TIMER_INTERVAL_MIN = 100;
inline constexpr int APP_END_TIMER_INTERVAL_MAX = 24 * 60 * 60 * 1000; // 1 day

using AppsMap = QHash<qint64, QString>;
using AppIdsArray = QVector<qint64>;

quint32 obsoleteAppsDriveMask()
{
    if (!ini().progPurgeOnMounted())
        return -1;

    return FileUtil::mountedDriveMask(FileUtil::driveMask());
}

QVariantList appActionVars(const App &app)
{
    return { app.appId, app.blocked, app.ask, app.killProcess, DbVar::nullable(app.publisherId),
        app.trustPublisher, app.checkFileChanges };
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

        emitAppAlerted(hasAskedAlerts());
    });
}

void ConfAppManager::setupAppEndTimer()
{
    connect(logManager(), &LogManager::systemTimeChanged, this, &ConfAppManager::updateAppEndTimer);

    updateAppEndTimer();
}

void ConfAppManager::updateAppEndTimer()
{
    m_appEndTimer.stop();

    const qint64 endTimeMsecs =
            DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectMinEndApp).execute().toLongLong();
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
    if (hasAskedAlerts()) {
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

    if (ok && app.isAlertAsked()) {
        emitAppAlerted();
    }

    return ok;
}

void ConfAppManager::beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok)
{
    app.checkTrustPublisher();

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
        app.blockInet,
        app.blockLan,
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
        DbVar::nullable(app.proxyId),
        DbVar::nullable(app.bindId),
        app.zones.accept_mask,
        app.zones.reject_mask,
        DbVar::nullable(app.filtersText),
        DbVar::nullable(app.publisherId),
        app.trustPublisher,
        app.checkFileChanges,
        app.scheduleAction,
        DbVar::nullable(app.scheduleTime),
        DbVar::nullable(DateUtil::now(), onlyUpdate),
    };

    const char *sql = onlyUpdate ? ConfAppSql::sqlUpdateApp : ConfAppSql::sqlUpsertApp;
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

void ConfAppManager::endUpdateApps(const QVector<qint64> &changedAppIdList)
{
    if (changedAppIdList.isEmpty())
        return;

    emitAppUpdated();

    updateDriverApps(changedAppIdList);

    emit appsDriverUpdated(changedAppIdList);
}

void ConfAppManager::saveAppFiles(App &app, bool &ok)
{
    const QString &filePath = app.snapshotFilePath();

    if (!filePath.isEmpty()) {
        saveAppFile(app.appId, filePath, app.fileSnapshot, ok);
    }

    if (!ok)
        return;

    if (app.isWildcard) {
        deleteUnmatchedAppFiles(app, ok);
    } else {
        deleteOtherAppFiles(app, ok);
    }
}

void ConfAppManager::saveAppFile(
        qint64 appId, const QString &normPath, AppFileSnapshot &snapshot, bool &ok)
{
    if (snapshot.isEmpty()) {
        deleteAppFile(appId, normPath, ok);
        return;
    }

    if (snapshot.acceptTime.isNull()) {
        snapshot.acceptTime = DateUtil::now();
    }

    const QVariantList vars = ConfAppSql::appFileVars(appId, normPath, snapshot);

    DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlUpsertAppFile).vars(vars).executeOk();
}

void ConfAppManager::deleteAppFile(qint64 appId, const QString &normPath, bool &ok)
{
    DbQuery(sqliteDb(), &ok)
            .sql(ConfAppSql::sqlDeleteAppFile)
            .vars({ appId, normPath })
            .executeOk();
}

// The snapshots of the exact Program's former paths
void ConfAppManager::deleteOtherAppFiles(const App &app, bool &ok)
{
    DbQuery(sqliteDb(), &ok)
            .sql(ConfAppSql::sqlDeleteOtherAppFiles)
            .vars({ app.appId, app.appPath })
            .executeOk();
}

// The snapshots of the files no longer listed by the mask's text
void ConfAppManager::deleteUnmatchedAppFiles(const App &app, bool &ok)
{
    const QStringList paths = appFilePaths(app.appId);
    if (paths.isEmpty())
        return;

    const QStringList lines = ConfUtil::appTextLines(envManager()->expandString(app.appOriginPath));

    for (const QString &path : paths) {
        if (ConfUtil::appTextPathMatched(lines, path))
            continue;

        deleteAppFile(app.appId, path, ok);
        if (!ok)
            return;
    }
}

QStringList ConfAppManager::appFilePaths(qint64 appId)
{
    QStringList paths;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectAppFilePaths).vars({ appId }).prepare(stmt))
        return paths;

    while (stmt.step() == SqliteStmt::StepRow) {
        paths.append(stmt.columnText(0));
    }

    return paths;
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
    // The program of several paths is found by its first one
    normPath = FileUtil::normalizePath(StringUtil::firstLine(appOriginPath));

    return DbQuery(sqliteDb())
            .sql(ConfAppSql::sqlSelectAppIdByPath)
            .vars({ normPath })
            .execute()
            .toLongLong();
}

QSet<QString> ConfAppManager::noSnapshotAppPaths()
{
    QSet<QString> appPaths;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectNoSnapshotAppPaths).prepare(stmt))
        return appPaths;

    while (stmt.step() == SqliteStmt::StepRow) {
        if (const QString appPath = stmt.columnText(0); FileUtil::isAppFile(appPath)) {
            appPaths.insert(appPath);
        }
    }

    return appPaths;
}

AppFileSnapshot ConfAppManager::appFileSnapshot(qint64 appId, const QString &normPath)
{
    AppFileSnapshot snapshot;

    SqliteStmt stmt;
    if (DbQuery(sqliteDb())
                    .sql(ConfAppSql::sqlSelectAppFile)
                    .vars({ appId, normPath })
                    .prepareRow(stmt)) {
        ConfAppSql::fillAppFileSnapshot(snapshot, stmt, 0);
    }

    return snapshot;
}

bool ConfAppManager::addOrUpdateAppPath(const QString &appOriginPath, App::Action action)
{
    App app;
    // Only the wildcard program has effect of several paths
    app.isWildcard = ConfUtil::hasWildcard(appOriginPath) || appOriginPath.contains('\n');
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
    bool ok = false;

    beginWriteTransaction();

    beginAddOrUpdateApp(app, onlyUpdate, ok);

    if (ok) {
        // Alert
        const char *sql = (app.alerted && !onlyUpdate) ? ConfAppSql::sqlInsertAppAlert
                                                       : ConfAppSql::sqlDeleteAppAlert;

        DbQuery(sqliteDb()).sql(sql).vars({ app.appId }).executeOk();

        // Rules
        ok = saveRuleSetIds(ConfAppSql::sqlDeleteAppRules, ConfAppSql::sqlInsertAppRule, app.appId,
                app.ruleSet);
    }

    if (ok) {
        saveAppFiles(app, ok);
    }

    endTransaction(ok);

    if (ok) {
        endAddOrUpdateApp(app, onlyUpdate);
    }

    // The Program's former publisher
    if (ok && onlyUpdate) {
        confPublisherManager()->deleteUnusedPublishers();
    }

    return ok;
}

bool ConfAppManager::updateApp(App &app)
{
    return addOrUpdateApp(app, /*onlyUpdate=*/true);
}

bool ConfAppManager::updateAppName(qint64 appId, const QString &appName)
{
    if (!executeWrite(ConfAppSql::sqlUpdateAppName, { appId, appName }))
        return false;

    emitAppUpdated();

    return true;
}

bool ConfAppManager::acceptAppFileChanges(qint64 appId)
{
    bool ok = false;

    beginWriteTransaction();

    deleteAppFileRows({ appId }, ok);

    endTransaction(ok);

    if (!ok)
        return false;

    // The Program may be deleted meanwhile
    const App app = appById(appId);
    if (app.isValid()) {
        endAddOrUpdateApp(app, /*onlyUpdate=*/true);
    }

    return true;
}

bool ConfAppManager::updateAppFileSnapshot(const App &app, const QString &normPath)
{
    AppFileSnapshot snapshot = app.fileSnapshot;

    bool ok = true;

    beginWriteTransaction();

    saveAppFile(app.appId, normPath, snapshot, ok);

    endTransaction(ok);

    if (!ok)
        return false;

    // A mask's files aren't in the driver's conf
    if (!app.isWildcard) {
        endAddOrUpdateApp(app, /*onlyUpdate=*/true);
    }

    return true;
}

bool ConfAppManager::isAppFileChanged(const App &app, const QString &path,
        const AppFileSnapshot &file, IniOptions::FileChangeAskMode askMode)
{
    if (!app.hasSnapshotCheck(askMode))
        return false;

    if (!app.fileSnapshot.isEmpty()) {
        return file.isChanged(app.fileSnapshot, askMode);
    }

    // A mask's new file isn't taken as the first one, when the Program knows its higher version by
    // another path
    return hasNewerAppFile(app.appId, FileUtil::normalizePath(path), file);
}

bool ConfAppManager::hasNewerAppFile(
        qint64 appId, const QString &normPath, const AppFileSnapshot &file)
{
    if (file.signer.isEmpty())
        return false;

    const QVariantList vars = {
        appId,
        file.signer,
        DbVar::nullable(file.signerRoot),
        QString('\\' + FileUtil::fileName(normPath)),
    };

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectPublisherAppFiles).vars(vars).prepare(stmt))
        return false;

    while (stmt.step() == SqliteStmt::StepRow) {
        AppFileSnapshot snapshot;
        ConfAppSql::fillAppFileSnapshot(snapshot, stmt, 0);

        if (file.isDowngrade(snapshot))
            return true;
    }

    return false;
}

QVector<AppFileRow> ConfAppManager::maskAppFiles()
{
    QVector<AppFileRow> rows;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectMaskAppFiles).prepare(stmt))
        return rows;

    while (stmt.step() == SqliteStmt::StepRow) {
        AppFileRow row;
        ConfAppSql::fillAppFileSnapshot(row.snapshot, stmt, 0);
        row.appId = stmt.columnInt64(APP_FILE_FIELDS_COUNT);
        row.path = stmt.columnText(APP_FILE_FIELDS_COUNT + 1);

        rows.append(row);
    }

    return rows;
}

bool ConfAppManager::purgeAppFiles()
{
    QVector<AppFileRow> rows = maskAppFiles();

    // The files of a not mounted drive aren't deleted
    const quint32 driveMask = FileUtil::mountedDriveMask(FileUtil::driveMask());

    for (AppFileRow &row : rows) {
        const bool isMounted = (FileUtil::driveMaskByPath(row.path) & driveMask) != 0;

        row.missing = isMounted && !AppInfoUtil::fileExists(row.path);
    }

    const auto obsoleteRows = AppFilePurge::obsoleteRows(rows, APP_FILE_MISSING_MAX_COUNT);
    if (obsoleteRows.isEmpty())
        return true;

    bool ok = true;

    beginWriteTransaction();

    for (const AppFileRow &row : obsoleteRows) {
        deleteAppFile(row.appId, row.path, ok);
        if (!ok)
            break;
    }

    endTransaction(ok);

    return ok;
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

    confPublisherManager()->deleteUnusedPublishers();

    return ok;
}

bool ConfAppManager::addAlertedApp(qint64 appId, const QString &normFilePath)
{
    bool alerted = false;
    const bool ok = saveAppAlert(appId, normFilePath, alerted);

    // The already alerted or deleted app isn't alerted again
    if (!ok || !alerted)
        return ok;

    const App app = appById(appId);

    if (app.isAlertAsked()) {
        emitAppAlerted();
    }
    emitAppUpdated();

    // Its next process is asked at once, not after its file's check
    return updateDriverUpdateAppConf(app);
}

bool ConfAppManager::saveAppAlert(qint64 appId, const QString &normFilePath, bool &alerted)
{
    bool ok = true;

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok)
            .sql(ConfAppSql::sqlInsertAppAlert)
            .vars({ appId, DbVar::nullable(normFilePath) })
            .executeOk();
    alerted = (sqliteDb()->changes() != 0);

    // The file isn't confirmed by the trusted publisher
    if (ok && !normFilePath.isEmpty()) {
        DbQuery(sqliteDb(), &ok)
                .sql(ConfAppSql::sqlResetAppTrustPublisher)
                .vars({ appId })
                .executeOk();
        alerted |= (sqliteDb()->changes() != 0);
    }

    endTransaction(ok);

    return ok;
}

bool ConfAppManager::resetAlertedAppFile(qint64 appId, const QString &normFilePath)
{
    return executeWrite(ConfAppSql::sqlResetAppAlertFile, { appId, normFilePath });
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

    const bool ok = DbQuery(sqliteDb()).sql(ConfAppSql::sqlDeleteAppAlerts).executeOk();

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

    const auto resList = deleteAppRows(appId, ok);

    endTransaction(ok);

    if (ok && !resList.isEmpty()) {
        const bool appIsWildcard = resList.at(0).toBool();
        const QString appPath = resList.at(1).toString();

        // The driver keeps the path listed by a wildcard app: update the full config
        if (appIsWildcard || !updateDriverDeleteApp(appPath)) {
            isWildcard = true;
        }

        emitAppsChanged();

        emit appDeleted(appId, appPath);
    }

    return ok;
}

QVariantList ConfAppManager::deleteAppRows(qint64 appId, bool &ok)
{
    const QVariantList vars = { appId };

    const auto resList =
            DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteApp).vars(vars).execute(2).toList();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppRules).vars(vars).executeOk();
    }

    if (ok) {
        deleteAppFileRows(vars, ok);
    }

    return resList;
}

// The Program's files' snapshots and its alert
void ConfAppManager::deleteAppFileRows(const QVariantList &vars, bool &ok)
{
    DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppFiles).vars(vars).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppAlert).vars(vars).executeOk();
    }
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
    return updateAppsAction(
            appIdList, /*isWildcard=*/(appIdList.size() > 7), [&](qint64 appId, bool &isWildcard) {
                return updateAppBlocked(appId, action, isWildcard);
            });
}

bool ConfAppManager::updateAppsTimer(const QVector<qint64> &appIdList, int minutes)
{
    const auto scheduleTime = (minutes > 0) ? DateUtil::now().addSecs(minutes * 60) : QDateTime();

    const bool ok =
            updateAppsAction(appIdList, /*isWildcard=*/false, [&](qint64 appId, bool &isWildcard) {
                return updateAppTimer(appId, scheduleTime, isWildcard);
            });

    updateAppEndTimer();

    return ok;
}

template<class Func>
bool ConfAppManager::updateAppsAction(
        const QVector<qint64> &appIdList, bool isWildcard, Func &&updateFn)
{
    bool ok = true;

    for (const qint64 appId : appIdList) {
        if (!updateFn(appId, isWildcard)) {
            ok = false;
            break;
        }
    }

    if (isWildcard) {
        updateDriverConf();
    }

    // The exact Programs' former ones
    confPublisherManager()->deleteUnusedPublishers();

    emit appsDriverUpdated(appIdList);

    return ok;
}

template<class Func>
bool ConfAppManager::updateAppsBatch(const QVector<qint64> &appIdList, Func &&updateFn)
{
    if (appIdList.isEmpty())
        return true;

    bool ok = true;
    QVector<qint64> changedAppIdList;

    beginWriteTransaction();

    for (const qint64 appId : appIdList) {
        App app;
        if (!loadAppById(app, appId))
            continue; // deleted

        bool changed = false;
        if (!updateFn(app, changed)) {
            ok = false;
            break;
        }
        if (changed) {
            changedAppIdList.append(appId);
        }
    }

    endTransaction(ok);

    if (ok) {
        endUpdateApps(changedAppIdList);
    }

    return ok;
}

template<class T, class Func>
bool ConfAppManager::updateAppsField(
        const QVector<qint64> &appIdList, T App::*field, const char *sql, Func &&newValue)
{
    return updateAppsBatch(appIdList, [&](const App &app, bool &changed) {
        const T oldValue = app.*field;
        const T value = newValue(oldValue);
        if (value == oldValue)
            return true;

        changed = DbQuery(sqliteDb()).sql(sql).vars({ app.appId, value }).executeOk();
        return changed;
    });
}

bool ConfAppManager::updateAppsGroup(
        const QVector<qint64> &appIdList, quint8 groupId, bool enabled)
{
    if (groupId == 0 || groupId > ConfUtil::groupMaxCount())
        return false;

    const quint32 groupBit = Group::groupBit(groupId);

    return updateAppsField(appIdList, &App::groups, ConfAppSql::sqlUpdateAppGroups,
            [&](quint32 groups) { return enabled ? (groups | groupBit) : (groups & ~groupBit); });
}

bool ConfAppManager::addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId)
{
    return updateAppsBatch(
            appIdList, [&](App &app, bool &changed) { return addAppRule(app, ruleId, changed); });
}

bool ConfAppManager::updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId)
{
    return updateAppsField(appIdList, &App::proxyId, ConfAppSql::sqlUpdateAppProxy,
            [&](quint8) { return proxyId; });
}

bool ConfAppManager::updateAppsBind(const QVector<qint64> &appIdList, quint8 bindId)
{
    return updateAppsField(
            appIdList, &App::bindId, ConfAppSql::sqlUpdateAppBind, [&](quint8) { return bindId; });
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
    const bool wasNew = app.alerted || (app.trustPublisher && !app.isWildcard);
    app.alerted = false;
    app.resetTrustPublisher();

    if (!wasNew && app.action() == action)
        return false;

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
    app.resetTrustPublisher();
    app.setAction(timerDisabled ? App::ActionBlock : App::ActionAllow);
    app.scheduleAction = timerDisabled ? App::ActionAllow : App::ActionBlock;
    app.scheduleTime = scheduleTime;

    if (!saveAppTimer(app))
        return false;

    updateDriverUpdateAppOrConf(app, isWildcard);

    return true;
}

bool ConfAppManager::addAppRule(App &app, quint16 ruleId, bool &changed)
{
    if (app.ruleSet.contains(ruleId))
        return true;

    if (app.ruleSet.size() >= ConfUtil::ruleSetMaxCount()) {
        qCWarning(LC) << "Rule set is full:" << app.appId;
        return false;
    }

    app.ruleSet.append(ruleId);
    changed = saveRuleSetIds(
            ConfAppSql::sqlDeleteAppRules, ConfAppSql::sqlInsertAppRule, app.appId, app.ruleSet);
    return changed;
}

bool ConfAppManager::hasAskedAlerts()
{
    return !alertedAppIds(/*onlyAsked=*/true).isEmpty();
}

QVector<qint64> ConfAppManager::alertedAppIds(bool onlyAsked)
{
    const char *sql =
            onlyAsked ? ConfAppSql::sqlSelectAskedAppAlertIds : ConfAppSql::sqlSelectAppAlertIds;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).prepare(stmt))
        return {};

    return DbUtil::stepIds(&stmt);
}

QVector<qint64> ConfAppManager::collectObsoleteApps(bool withParked)
{
    QVector<qint64> appIdList;

    const char *sql =
            withParked ? ConfAppSql::sqlSelectAppsWithParked : ConfAppSql::sqlSelectAppsToPurge;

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
    return DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectApps).walkRows([&](const SqliteStmt &stmt) {
        App app;
        fillApp(app, stmt);

        return func(app);
    });
}

bool ConfAppManager::walkTrustedPublishers(
        const std::function<walkTrustedPublishersCallback> &func) const
{
    return confPublisherManager()->walkTrustedPublishers(func);
}

bool ConfAppManager::saveAppBlocked(const App &app)
{
    return saveAppAction(app, ConfAppSql::sqlUpdateAppBlocked, appActionVars(app));
}

bool ConfAppManager::saveAppTimer(const App &app)
{
    const QVariantList vars = appActionVars(app)
            << app.scheduleAction << DbVar::nullable(app.scheduleTime);

    return saveAppAction(app, ConfAppSql::sqlUpdateAppTimer, vars);
}

bool ConfAppManager::saveAppAction(const App &app, const char *sql, const QVariantList &vars)
{
    bool ok = true;

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok).sql(sql).vars(vars).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppAlert).vars({ app.appId }).executeOk();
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
    if (!stmt.prepare(sqliteDb(), ConfAppSql::sqlSelectEndedApps))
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

            if (!app.canTrustPublisher()) {
                app.resetTrustPublisher();
            }

            updateApp(app);
        }
    }

    if (!appIdListToRemove.isEmpty()) {
        deleteApps(appIdListToRemove);
    }

    updateAppEndTimer();
}

bool ConfAppManager::importAppsBackup(const QString &path)
{
    const QString backupFilePath = backupDbFilePath(FileUtil::pathSlash(path));

    const QLatin1String schemaName("backup");

    if (!sqliteDb()->attach(schemaName, backupFilePath)) {
        qCWarning(LC) << "Open backup error:" << sqliteDb()->errorMessage() << backupFilePath;
        return false;
    }

    beginWriteTransaction();

    bool ok = ConfAppBackup::importApps(sqliteDb(), schemaName);

    endTransaction(ok);

    if (!ok) {
        qCWarning(LC) << "Import apps backup error:" << sqliteDb()->errorMessage();
    }

    sqliteDb()->detach(schemaName);

    if (ok) {
        updateDriverConf();

        emitAppsChanged();
    }

    return ok;
}

bool ConfAppManager::updateDriverConf(bool onlyFlags)
{
    ConfBuffer confBuf;

    const auto &conf = Fort::conf();
    const ConfDriverState state = Fort::confManager()->driverConfState();
    const DefaultProxy defaultProxy = conf.defaultProxy();
    const quint64 relayPorts = state.proxies.relay_ports.v;

    // The default Proxy (in the Apps' data) and the Proxies' relay ports aren't in the flags
    if (defaultProxy != m_driverDefaultProxy || relayPorts != m_driverRelayPorts) {
        onlyFlags = false;
    }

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

    m_driverDefaultProxy = defaultProxy;
    m_driverRelayPorts = relayPorts;

    return true;
}

bool ConfAppManager::loadAppById(App &app, qint64 appId)
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectAppById).vars({ appId }).prepareRow(stmt))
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
    app.blockInet = stmt.columnBool(13);
    app.blockLan = stmt.columnBool(14);
    app.parked = stmt.columnBool(15);
    app.logStat = stmt.columnBool(16);
    app.logAllowedConn = stmt.columnBool(17);
    app.logBlockedConn = stmt.columnBool(18);
    app.blocked = stmt.columnBool(19);
    app.ask = stmt.columnBool(20);
    app.killProcess = stmt.columnBool(21);
    app.groups = stmt.columnUInt(22);
    app.inLimitEnabled = stmt.columnBool(23);
    app.outLimitEnabled = stmt.columnBool(24);
    app.speedLimits.in_limit_id = stmt.columnUInt(25);
    app.speedLimits.out_limit_id = stmt.columnUInt(26);
    app.proxyId = stmt.columnUInt(27);
    app.bindId = stmt.columnUInt(28);
    app.zones.accept_mask = stmt.columnUInt(29);
    app.zones.reject_mask = stmt.columnUInt(30);
    app.filtersText = stmt.columnText(31);
    app.publisherId = stmt.columnUInt(32);
    app.trustPublisher = stmt.columnBool(33);
    app.checkFileChanges = stmt.columnBool(34);
    ConfAppSql::fillAppFileSnapshot(app.fileSnapshot, stmt, 35);
    app.ruleSet = ConfUtil::parseRuleSetIds(stmt.columnText(44));
    app.scheduleAction = stmt.columnInt(45);
    app.scheduleTime = stmt.columnDateTime(46);
    app.creatTime = stmt.columnDateTime(47);
    app.alerted = stmt.columnBool(48);
    app.alertFilePath = stmt.columnText(49);
    app.publisherAllowed = stmt.columnBool(50);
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
    confBuf.setDefaultProxy(Fort::conf().defaultProxy());
    confBuf.setProxies(Fort::confProxyManager()->proxyMasks());
    confBuf.setFileChangeAskMode(IniOptions::FileChangeAskMode(ini().fileChangeAskMode()));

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
