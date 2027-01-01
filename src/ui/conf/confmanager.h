#ifndef CONFMANAGER_H
#define CONFMANAGER_H

#include <QObject>
#include <QTimer>

#include <functional>

#include <sqlite/sqliteutilbase.h>

#include <conf/firewallconf.h>
#include <util/classhelpers.h>
#include <util/conf/hostrefs.h>
#include <util/ioc/iocservice.h>
#include <util/service/serviceinfo.h>

class ConfBuffer;
class IniUser;
class ServiceInfoManager;
class Settings;
class TaskInfo;

struct ConfDriverState;
struct FilterSimConn;

class ConfManager : public QObject, public IocService, public SqliteUtilBase
{
    Q_OBJECT

public:
    explicit ConfManager(const QString &filePath, QObject *parent = nullptr, quint32 openFlags = 0);
    CLASS_DELETE_COPY_MOVE(ConfManager)

    SqliteDb *sqliteDb() const override { return m_sqliteDb.data(); }

    FirewallConf &conf() { return m_conf; }
    const FirewallConf &conf() const { return m_conf; }

    QString errorMessage() const { return m_errorMessage; }

    // The host() filters' ids of the driver's Rules and Programs
    const HostRefs &hostRefs() const { return m_hostRefs; }

    // Writes the driver's conf buffer with the host() filters' ids
    bool writeConfBuffer(ConfBuffer &confBuf, const std::function<bool()> &write);

    void setUp() override;

    bool checkCanMigrate(Settings *settings) const;

    bool loadConf(FirewallConf &conf);
    void load();
    void reload();

    // The conf can be saved, else the error message is set
    bool validateConf(const FirewallConf &conf);

    bool save(FirewallConf &newConf, IniOptions &ini);
    virtual bool saveConf(FirewallConf &conf, IniOptions &ini);
    void applySavedConf(FirewallConf &newConf);

    bool saveFlags();
    void saveIni();

    // Saves the ini's change made not by the Options window, as its one: the clients reload it
    bool saveIniChanged(IniOptions &ini);

    void saveIniUser();
    void saveIniUser(IniUser &iniUser, bool onlyFlags = false);

    QVariant toPatchVariant(const IniOptions &ini, bool onlyFlags, uint editedFlags) const;
    virtual bool saveVariant(const QVariant &confVar);

    bool loadTasks(const QList<TaskInfo *> &taskInfos);
    bool saveTasks(const QList<TaskInfo *> &taskInfos);

    // Exports the statistics too, or removes its earlier export: the options are exported even on
    // its failure
    bool exportBackup(const QString &path, bool withStat = true);
    virtual bool exportMasterBackup(const QString &path);

    // Imports the statistics too: nothing else is imported on its failure
    bool importBackup(const QString &path);
    virtual bool importMasterBackup(const QString &path);

    virtual bool checkPassword(const QString &password);

    virtual bool simulateConn(FilterSimConn &simConn);

    ConfDriverState driverConfState() const;

    bool validateDriver();

    void updateDriverServices(const QVector<ServiceInfo> &services, int runningServicesCount);

    void updateServices();

signals:
    void aboutToImport();
    void imported();
    void confChanged(bool onlyFlags, uint editedFlags);
    void iniChanged();
    void iniUserChanged(bool onlyFlags);
    void hostRefsChanged();

protected:
    void setErrorMessage(const QString &errorMessage) { m_errorMessage = errorMessage; }

    bool exportConfBackup(const QString &path);

    bool importConfBackup(const QString &path);
    bool importUserIni(const QString &path);

    virtual void setupTimers();

    virtual void applyFilterOffSeconds();
    virtual void applyAutoLearnSeconds();
    virtual void clearInitialAutoLearn();

    virtual void setupDefaultPresetRules(bool isNewConf);

private:
    void switchFilterOff();
    void switchAutoLearn();

    void updateAutoLearnOff();

    void checkHostRefsChanged();

    bool setupDb();

    void setupDefault(FirewallConf &conf) const;

    void updateOwnProcessServices(ServiceInfoManager *serviceInfoManager);

    bool loadFromDb(FirewallConf &conf, bool &isNew);
    bool saveToDb(const FirewallConf &conf);

    void saveIniEdited();
    bool checkSaved(bool ok);

    void saveTasksByIni(const IniOptions &ini);

    bool loadTask(TaskInfo *taskInfo);
    bool saveTask(TaskInfo *taskInfo);

private:
    bool m_savedAutoLearn : 1 = false;

    SqliteDbPtr m_sqliteDb;

    QString m_errorMessage;

    FirewallConf m_conf;

    HostRefs m_hostRefs;

    QTimer m_filterOffTimer;
    QTimer m_autoLearnTimer;
};

#endif // CONFMANAGER_H
