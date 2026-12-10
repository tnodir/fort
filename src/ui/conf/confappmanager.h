#ifndef CONFAPPMANAGER_H
#define CONFAPPMANAGER_H

#include <QHash>
#include <QObject>

#include <conf/app.h>
#include <conf/publisher.h>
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

    /* The exact paths of the Programs checking their files' changes: path -> has a snapshot */
    QHash<QString, bool> checkFileAppPaths();

    /* Keeps the Program's alert, unlike updateApp() */
    bool updateAppFileSnapshot(const App &app);

    QVector<Publisher> publishers();
    quint16 publisherIdBySigner(const QString &signer);
    QString publisherNameById(quint16 publisherId);

    /* Adds the publisher, if its signer is new; fills its id */
    virtual bool addPublisher(Publisher &publisher);
    /* Deletes the publisher, if no Program refers to it */
    virtual bool deletePublisher(quint16 publisherId);

    virtual bool addOrUpdateAppPath(const QString &appOriginPath, App::Action action);

    virtual bool addOrUpdateApp(App &app, bool onlyUpdate = false);
    virtual bool updateApp(App &app);
    virtual bool updateAppName(qint64 appId, const QString &appName);
    virtual bool deleteApps(const QVector<qint64> &appIdList);
    /* Alerts the Program in the driver too */
    virtual bool addAlertedApp(qint64 appId);
    virtual bool deleteAlertedApps();
    virtual bool clearAlerts();
    virtual bool purgeApps();
    virtual bool updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action);
    virtual bool updateAppsTimer(const QVector<qint64> &appIdList, int minutes);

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

private:
    void setupByConfIni();

    bool addPublisherApp(Publisher &publisher);
    bool deletePublisherApps(const QString &signer);

    bool addApp(App &app);

    void beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok);
    void endAddOrUpdateApp(const App &app, bool onlyUpdate);

    /* The publisher's existing Program without a path, to take the added or converted one */
    qint64 checkPublisherApp(App &app, const QString &oldAppPath);
    /* The publisher's Program takes the action of the added or converted one */
    bool replaceByPublisherApp(App &app, qint64 publisherAppId);

    QString appPathById(qint64 appId);

    bool deleteApp(qint64 appId, bool &isWildcard);

    bool updateAppBlocked(qint64 appId, App::Action action, bool &isWildcard);
    bool checkAppBlockedChanged(App &app, App::Action action);

    bool updateAppTimer(qint64 appId, QDateTime scheduleTime, bool &isWildcard);

    bool saveAppBlocked(const App &app);
    bool saveAppTimer(const App &app);
    void updateAppEndTimes();

    QVector<qint64> alertedAppIds();
    QVector<qint64> appIdsBySql(const char *sql, const QVariantList &vars = {});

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
    bool m_allowWindowsPublisher = false;

    TriggerTimer m_appAlertedTimer;
    TriggerTimer m_appsChangedTimer;
    TriggerTimer m_appUpdatedTimer;

    QTimer m_appEndTimer;

    QHash<QString, quint16> m_publisherIdsCache;
    QHash<quint16, QString> m_publisherNamesCache;
};

#endif // CONFAPPMANAGER_H
