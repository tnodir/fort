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
#include <util/stringutil.h>
#include <util/variantutil.h>

#include "confappbackup.h"
#include "confappsql.h"
#include "confmanager.h"
#include "confproxymanager.h"
#include "firewallconf.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("confApp");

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
        DbVar::nullable(app.proxyId),
        DbVar::nullable(app.bindId),
        app.zones.accept_mask,
        app.zones.reject_mask,
        DbVar::nullable(app.filtersText),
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

    endTransaction(ok);

    if (ok) {
        endAddOrUpdateApp(app, onlyUpdate);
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
    const bool ok =
            DbQuery(sqliteDb()).sql(ConfAppSql::sqlInsertAppAlert).vars({ appId }).executeOk();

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

    const QVariantList vars = { appId };

    const auto resList =
            DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteApp).vars(vars).execute(2).toList();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppAlert).vars(vars).executeOk();
    }

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppRules).vars(vars).executeOk();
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

template<class Func>
bool ConfAppManager::updateAppsBatch(const QVector<qint64> &appIdList, Func &&updateFn)
{
    if (appIdList.isEmpty())
        return true;

    bool ok = true;
    QVector<qint64> changedAppIdList;

    beginWriteTransaction();

    for (const qint64 appId : appIdList) {
        bool changed = false;
        if (!updateFn(appId, changed)) {
            ok = false;
            break;
        }
        if (changed) {
            changedAppIdList.append(appId);
        }
    }

    endTransaction(ok);

    if (ok && !changedAppIdList.isEmpty()) {
        emitAppUpdated();

        updateDriverApps(changedAppIdList);

        emit appsDriverUpdated(changedAppIdList);
    }

    return ok;
}

bool ConfAppManager::updateAppsGroup(
        const QVector<qint64> &appIdList, quint8 groupId, bool enabled)
{
    if (groupId == 0 || groupId > ConfUtil::groupMaxCount())
        return false;

    const quint32 groupBit = (quint32(1) << (groupId - 1));

    return updateAppsBatch(appIdList, [this, groupBit, enabled](qint64 appId, bool &changed) {
        return updateAppGroup(appId, groupBit, enabled, changed);
    });
}

bool ConfAppManager::addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId)
{
    m_ruleSetFullAppId = 0;

    return updateAppsBatch(appIdList, [this, ruleId](qint64 appId, bool &changed) {
        return addAppRule(appId, ruleId, changed);
    });
}

bool ConfAppManager::updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId)
{
    return updateAppsBatch(appIdList, [this, proxyId](qint64 appId, bool &changed) {
        return updateAppProxy(appId, proxyId, changed);
    });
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

bool ConfAppManager::updateAppGroup(qint64 appId, quint32 groupBit, bool enabled, bool &changed)
{
    App app;
    if (!loadAppById(app, appId))
        return true;

    const quint32 newGroups = enabled ? (app.groups | groupBit) : (app.groups & ~groupBit);
    if (newGroups == app.groups)
        return true;

    app.groups = newGroups;
    if (!DbQuery(sqliteDb())
                    .sql(ConfAppSql::sqlUpdateAppGroups)
                    .vars({ appId, app.groups })
                    .executeOk()) {
        return false;
    }

    changed = true;
    return true;
}

bool ConfAppManager::addAppRule(qint64 appId, quint16 ruleId, bool &changed)
{
    App app;
    if (!loadAppById(app, appId) || app.ruleSet.contains(ruleId))
        return true;

    if (app.ruleSet.size() >= ConfUtil::ruleSetMaxCount()) {
        m_ruleSetFullAppId = appId;
        qCWarning(LC) << "Rule set is full:" << appId;
        return false;
    }

    app.ruleSet.append(ruleId);
    changed = saveRuleSetIds(
            ConfAppSql::sqlDeleteAppRules, ConfAppSql::sqlInsertAppRule, app.appId, app.ruleSet);
    return changed;
}

bool ConfAppManager::updateAppProxy(qint64 appId, quint8 proxyId, bool &changed)
{
    App app;
    if (!loadAppById(app, appId) || app.proxyId == proxyId)
        return true;

    app.proxyId = proxyId;
    if (!DbQuery(sqliteDb())
                    .sql(ConfAppSql::sqlUpdateAppProxy)
                    .vars({ appId, DbVar::nullable(app.proxyId) })
                    .executeOk()) {
        return false;
    }

    changed = true;
    return true;
}

QVector<qint64> ConfAppManager::alertedAppIds()
{
    QVector<qint64> appIdList;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectAppAlertIds).prepare(stmt))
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

bool ConfAppManager::saveAppBlocked(const App &app)
{
    bool ok = true;

    beginWriteTransaction();

    const QVariantList vars = { app.appId, app.blocked, app.ask, app.killProcess };

    DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlUpdateAppBlocked).vars(vars).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlDeleteAppAlert).vars({ app.appId }).executeOk();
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

    DbQuery(sqliteDb(), &ok).sql(ConfAppSql::sqlUpdateAppTimer).vars(vars).executeOk();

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
    return DbQuery(sqliteDb()).sql(ConfAppSql::sqlSelectMaxAlertAppId).execute().toLongLong();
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
    const quint8 defaultProxyId = conf.defaultProxyId();
    const quint64 relayPorts = state.proxies.relay_ports.v;

    // The default Proxy (in the Apps' data) and the Proxies' relay ports aren't in the flags
    if (defaultProxyId != m_driverDefaultProxyId || relayPorts != m_driverRelayPorts) {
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

    m_driverDefaultProxyId = defaultProxyId;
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
    app.proxyId = stmt.columnUInt(26);
    app.bindId = stmt.columnUInt(27);
    app.zones.accept_mask = stmt.columnUInt(28);
    app.zones.reject_mask = stmt.columnUInt(29);
    app.filtersText = stmt.columnText(30);
    app.ruleSet = ConfUtil::parseRuleSetIds(stmt.columnText(31));
    app.scheduleAction = stmt.columnInt(32);
    app.scheduleTime = stmt.columnDateTime(33);
    app.alerted = stmt.columnBool(34);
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
    confBuf.setDefaultProxyId(Fort::conf().defaultProxyId());
    confBuf.setProxies(Fort::confProxyManager()->proxyMasks());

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
