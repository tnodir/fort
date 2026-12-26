#ifndef CONFAPPMANAGER_H
#define CONFAPPMANAGER_H

#include <QObject>

#include <conf/app.h>
#include <util/classhelpers.h>
#include <util/conf/confappswalker.h>
#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "confmanagerbase.h"

class LogEntryApp;

class ConfAppManager : public ConfManagerBase, public ConfAppsWalker, public IocService
{
    Q_OBJECT

public:
    explicit ConfAppManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfAppManager)

    void setUp() override;

    void logApp(const LogEntryApp &logEntry);

    App appById(qint64 appId);
    App appByPath(const QString &appPath);

    /* By the id, else by the path: the program may be removed */
    App appByIdOrPath(qint64 appId, const QString &appPath);

    qint64 appIdByPath(const QString &appOriginPath, QString &normPath);

    virtual bool addOrUpdateAppPath(const QString &appOriginPath, App::Action action);

    virtual bool addOrUpdateApp(App &app, bool onlyUpdate = false);
    bool updateApp(App &app);
    virtual bool updateAppName(qint64 appId, const QString &appName);
    virtual bool deleteApps(const QVector<qint64> &appIdList);
    /* Alerts the Program in the driver too */
    virtual bool addAlertedApp(qint64 appId);
    virtual bool deleteAlertedApps();
    virtual bool clearAlerts();
    virtual bool purgeApps();
    virtual bool updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action);
    virtual bool updateAppsTimer(const QVector<qint64> &appIdList, int minutes);
    virtual bool updateAppsGroup(const QVector<qint64> &appIdList, quint8 groupId, bool enabled);
    virtual bool addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId);
    virtual bool updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId);
    qint64 ruleSetFullAppId() const { return m_ruleSetFullAppId; }

    bool walkApps(const std::function<walkAppsCallback> &func) const override;

    qint64 getAlertAppId();

    QVector<qint64> collectObsoleteApps(bool withParked = false);

    virtual bool importAppsBackup(const QString &path);

    virtual bool canUpdateDriverConf() const { return true; }
    virtual bool updateDriverConf(bool onlyFlags = false);

signals:
    void appAlerted(bool alerted = true);
    void appsChanged();
    void appUpdated();
    void appDeleted(qint64 appId);

    /* The programs' conf is updated in the driver */
    void appsDriverUpdated(const QVector<qint64> &appIdList);

protected:
    virtual void setupConfManager();

    virtual void setupAppEndTimer();
    void updateAppEndTimer();

    void checkAppAlerted();

    void setRuleSetFullAppId(qint64 appId) { m_ruleSetFullAppId = appId; }

private:
    bool addApp(App &app);

    void beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok);
    void endAddOrUpdateApp(const App &app, bool onlyUpdate);

    bool deleteApp(qint64 appId, bool &isWildcard);

    bool updateAppBlocked(qint64 appId, App::Action action, bool &isWildcard);
    bool checkAppBlockedChanged(App &app, App::Action action);

    template<class Func>
    bool updateAppsBatch(const QVector<qint64> &appIdList, Func &&updateFn);

    bool updateAppTimer(qint64 appId, QDateTime scheduleTime, bool &isWildcard);
    bool updateAppGroup(qint64 appId, quint32 groupBit, bool enabled, bool &changed);
    bool addAppRule(qint64 appId, quint16 ruleId, bool &changed);
    bool updateAppProxy(qint64 appId, quint8 proxyId, bool &changed);

    bool saveAppBlocked(const App &app);
    bool saveAppTimer(const App &app);
    void updateAppEndTimes();

    QVector<qint64> alertedAppIds();

private:
    void emitAppAlerted(bool alerted = true);
    void emitAppsChanged();
    void emitAppUpdated();

    bool loadAppById(App &app, qint64 appId);
    static void fillApp(App &app, const SqliteStmt &stmt);

    bool updateDriverDeleteApp(const QString &appPath);
    bool updateDriverUpdateApp(const App &app, bool remove = false);
    bool updateDriverUpdateAppConf(const App &app);
    void updateDriverUpdateAppOrConf(const App &app, bool &isWildcard);
    void updateDriverApps(const QVector<qint64> &appIdList);

private:
    bool m_alerted = false;

    // The default Proxy and the Proxies' relay ports, last written to the driver
    quint8 m_driverDefaultProxyId = 0;
    quint64 m_driverRelayPorts = 0;

    qint64 m_ruleSetFullAppId = 0;

    TriggerTimer m_appAlertedTimer;
    TriggerTimer m_appsChangedTimer;
    TriggerTimer m_appUpdatedTimer;

    QTimer m_appEndTimer;
};

#endif // CONFAPPMANAGER_H
