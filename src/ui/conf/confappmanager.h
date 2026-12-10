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

    /* The snapshot of the Program's file: of its path or a file under its mask */
    AppFileSnapshot appFileSnapshot(qint64 appId, const QString &normPath);
    /* Saves the Program's snapshot of the file; keeps the Program's alert, unlike updateApp() */
    bool updateAppFileSnapshot(const App &app, const QString &normPath);

    QVector<Publisher> publishers();
    quint16 publisherIdBySigner(const QString &signer);
    QString publisherNameById(quint16 publisherId);

    /* Adds the publisher, if its signer is new; fills its id */
    virtual bool addPublisher(Publisher &publisher);
    /* Deletes the publisher, if no Program refers to it */
    virtual bool deletePublisher(quint16 publisherId);

    virtual bool addOrUpdateAppPath(const QString &appOriginPath, App::Action action);

    virtual bool addOrUpdateApp(App &app, bool onlyUpdate = false);
    bool updateApp(App &app);
    virtual bool updateAppName(qint64 appId, const QString &appName);
    /* Forgets the snapshots of all the Program's files and its alert: their next ones are taken */
    virtual bool acceptAppFileChanges(qint64 appId);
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

    /* By the columns: file_version, file_signer, signer_subject, sign_status, file_hash,
     * accept_time, prev_version, prev_hash, update_time */
    static void fillAppFileSnapshot(AppFileSnapshot &snapshot, const SqliteStmt &stmt, int column);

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

    /* Adds the publisher and its Program without a path marked by the code, unless the
     * publisher has such a Program */
    bool addPresetPublisherApp(Publisher &publisher, const char *presetCode);
    /* Deletes the marked Program, then the publisher, if no other Program refers to it */
    bool deletePresetPublisherApp(const Publisher &publisher, const char *presetCode);

    bool addApp(App &app);

    void beginAddOrUpdateApp(App &app, bool onlyUpdate, bool &ok);
    void endAddOrUpdateApp(const App &app, bool onlyUpdate);

    void saveAppFiles(App &app, bool &ok);
    void saveAppFile(qint64 appId, const QString &normPath, AppFileSnapshot &snapshot, bool &ok);
    void deleteUnmatchedAppFiles(const App &app, bool &ok);
    QStringList appFilePaths(qint64 appId);

    /* The publisher's existing Program without a path, to take the added or converted one */
    qint64 checkPublisherApp(App &app);
    /* The publisher's Program takes the action of the added or converted one, the converted
     * one is deleted with its own settings */
    bool replaceByPublisherApp(App &app, qint64 publisherAppId);

    QString appPathById(qint64 appId);

    bool deleteApp(qint64 appId, bool &isWildcard);
    QVariantList deleteAppRows(qint64 appId, bool &ok);

    bool updateAppBlocked(qint64 appId, App::Action action, bool &isWildcard);
    bool checkAppBlockedChanged(App &app, App::Action action);

    bool updateAppTimer(qint64 appId, QDateTime scheduleTime, bool &isWildcard);

    bool saveAppBlocked(const App &app);
    void saveAppBlockedRows(const App &app, bool &ok);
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

    // The default Proxy and the Proxies' relay ports, last written to the driver
    quint8 m_driverDefaultProxyId = 0;
    quint64 m_driverRelayPorts = 0;

    TriggerTimer m_appAlertedTimer;
    TriggerTimer m_appsChangedTimer;
    TriggerTimer m_appUpdatedTimer;

    QTimer m_appEndTimer;

    QHash<QString, quint16> m_publisherIdsCache;
    QHash<quint16, QString> m_publisherNamesCache;
};

#endif // CONFAPPMANAGER_H
