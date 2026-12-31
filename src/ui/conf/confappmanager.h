#ifndef CONFAPPMANAGER_H
#define CONFAPPMANAGER_H

#include <QObject>
#include <QSet>

#include <conf/app.h>
#include <util/classhelpers.h>
#include <util/conf/confappswalker.h>
#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "confmanagerbase.h"

class LogEntryApp;
struct AppFileRow;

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
    App appByConnApp(const ConnApp &app) { return appByIdOrPath(app.confAppId, app.appPath); }

    qint64 appIdByPath(const QString &appOriginPath, QString &normPath);

    /* The exact paths of the Programs checking their files' changes: path -> has a snapshot */
    QSet<QString> noSnapshotAppPaths();

    /* The snapshot of the Program's file: of its path or a file under its mask */
    AppFileSnapshot appFileSnapshot(qint64 appId, const QString &normPath);
    /* Saves the Program's snapshot of the file; keeps the Program's alert, unlike updateApp() */
    bool updateAppFileSnapshot(const App &app, const QString &normPath);
    /* The path's file differs from the Program's snapshot, if the Program checks it by the mode */
    bool isAppFileChanged(const App &app, const QString &path, const AppFileSnapshot &file,
            IniOptions::FileChangeAskMode askMode);
    /* Deletes the snapshots of the masks' deleted files, except the highest versions */
    bool purgeAppFiles();

    /* Adds the new Program; fills its id only, if the path has one already */
    bool addApp(App &app);
    virtual bool addOrUpdateAppPath(const QString &appOriginPath, App::Action action);

    virtual bool addOrUpdateApp(App &app, bool onlyUpdate = false);
    bool updateApp(App &app);
    virtual bool updateAppName(qint64 appId, const QString &appName);
    /* Forgets the snapshots of all the Program's files and its alert: their next ones are taken */
    virtual bool acceptAppFileChanges(qint64 appId);
    virtual bool deleteApps(const QVector<qint64> &appIdList);
    /* Alerts the Program in the driver too; another publisher's file ends the Program's trust */
    virtual bool addAlertedApp(qint64 appId, const QString &normFilePath = {});
    /* The alert of the path's file takes the file alerted next */
    bool resetAlertedAppFile(qint64 appId, const QString &normFilePath);
    virtual bool deleteAlertedApps();
    virtual bool clearAlerts();
    virtual bool purgeApps();
    virtual bool updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action);
    virtual bool updateAppsTimer(const QVector<qint64> &appIdList, int minutes);
    virtual bool updateAppsGroup(const QVector<qint64> &appIdList, quint8 groupId, bool enabled);
    virtual bool addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId);
    virtual bool updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId);
    virtual bool updateAppsBind(const QVector<qint64> &appIdList, quint8 bindId);

    bool walkApps(const std::function<walkAppsCallback> &func) const override;
    bool walkTrustedPublishers(
            const std::function<walkTrustedPublishersCallback> &func) const override;

    /* Is any alerted Program to be asked? */
    bool hasAskedAlerts();

    /* The last added first */
    QVector<qint64> alertedAppIds(bool onlyAsked = false);

    QVector<qint64> collectObsoleteApps(bool withParked = false);

    virtual bool importAppsBackup(const QString &path);

    virtual bool canUpdateDriverConf() const { return true; }
    virtual bool updateDriverConf(bool onlyFlags = false);

    /* By the columns of ConfAppSql::sqlSelectApp */
    static void fillApp(App &app, const SqliteStmt &stmt);

signals:
    void appAlerted(bool alerted = true);
    void appsChanged();
    void appUpdated();
    void appDeleted(qint64 appId, const QString &appPath);

    /* The programs' conf is updated in the driver */
    void appsDriverUpdated(const QVector<qint64> &appIdList);

protected:
    virtual void setupConfManager();

    virtual void setupAppEndTimer();
    void updateAppEndTimer();

    void checkAppAlerted();

private:
    void beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok);
    void endAddOrUpdateApp(const App &app, bool onlyUpdate);
    void endUpdateApps(const QVector<qint64> &changedAppIdList);

    void saveAppFiles(App &app, bool &ok);
    void saveAppFile(qint64 appId, const QString &normPath, AppFileSnapshot &snapshot, bool &ok);
    void deleteAppFile(qint64 appId, const QString &normPath, bool &ok);
    void deleteOtherAppFiles(const App &app, bool &ok);
    void deleteUnmatchedAppFiles(const App &app, bool &ok);
    /* The Program knows a higher version of the same publisher's file of the same name */
    bool hasNewerAppFile(qint64 appId, const QString &normPath, const AppFileSnapshot &file);
    QStringList appFilePaths(qint64 appId);
    QVector<AppFileRow> maskAppFiles();

    bool deleteApp(qint64 appId, bool &isWildcard);
    QVariantList deleteAppRows(qint64 appId, bool &ok);
    void deleteAppFileRows(const QVariantList &vars, bool &ok);

    bool saveAppAlert(qint64 appId, const QString &normFilePath, bool &alerted);

    bool updateAppBlocked(qint64 appId, App::Action action, bool &isWildcard);
    bool checkAppBlockedChanged(App &app, App::Action action);

    template<class Func>
    bool updateAppsAction(const QVector<qint64> &appIdList, bool isWildcard, Func &&updateFn);
    template<class Func>
    bool updateAppsBatch(const QVector<qint64> &appIdList, Func &&updateFn);

    // The newValue gets the program's old one
    template<class T, class Func>
    bool updateAppsField(
            const QVector<qint64> &appIdList, T App::*field, const char *sql, Func &&newValue);

    bool updateAppTimer(qint64 appId, QDateTime scheduleTime, bool &isWildcard);
    bool addAppRule(App &app, quint16 ruleId, bool &changed);

    bool saveAppBlocked(const App &app);
    bool saveAppTimer(const App &app);
    bool saveAppAction(const App &app, const char *sql, const QVariantList &vars);
    void updateAppEndTimes();

private:
    void emitAppAlerted(bool alerted = true);
    void emitAppsChanged();
    void emitAppUpdated();

    bool loadAppById(App &app, qint64 appId);

    bool updateDriverDeleteApp(const QString &appPath);
    bool updateDriverUpdateApp(const App &app, bool remove = false);
    bool updateDriverUpdateAppConf(const App &app);
    void updateDriverUpdateAppOrConf(const App &app, bool &isWildcard);
    void updateDriverApps(const QVector<qint64> &appIdList);

private:
    bool m_alerted = false;

    // The default Proxy and the Proxies' relay ports, last written to the driver
    DefaultProxy m_driverDefaultProxy;
    quint64 m_driverRelayPorts = 0;

    TriggerTimer m_appAlertedTimer;
    TriggerTimer m_appsChangedTimer;
    TriggerTimer m_appUpdatedTimer;

    QTimer m_appEndTimer;
};

#endif // CONFAPPMANAGER_H
