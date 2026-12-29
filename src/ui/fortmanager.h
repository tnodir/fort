#ifndef FORTMANAGER_H
#define FORTMANAGER_H

#include <QObject>

#include <util/classhelpers.h>

class FirewallConf;
class FortSettings;

struct ZonesData;

class FortManager : public QObject
{
    Q_OBJECT

public:
    explicit FortManager(QObject *parent = nullptr);
    ~FortManager() override;
    CLASS_DELETE_COPY_MOVE(FortManager)

    static void waitInstaller(const FortSettings &settings);

    bool checkRunningInstance(bool isService, bool isLaunch);

    void initialize();
    void start();

    static int install(const char *arg); // Returns the process's exit code
    static void uninstall(const char *arg = nullptr);

signals:
    void aboutToDestroy();

public slots:
    bool setServiceInstalled(bool install);

    bool installDriver();
    bool removeDriver();

    void quitProgram();

    void processRestartRequired(const QString &info = {});

    static void setupPortableResource();
    static void setupResources();

private:
    void setupThreadPool();

    void setupLogger();
    void setupProfile();
    void updateLogger();

    void createManagers();
    void deleteManagers();

    bool setupDriver();
    void closeDriver();

    void setupDriverManager();
    void checkDriverBlocked();
    void showDriverBlockedWarning();

    void checkStopDriver();
    void checkRemoveDriver();

    void checkReinstallDriver();
    void checkStartService();
    void checkDriverAccess();
    void askInstallService();

    bool canAskRemoveService() const;
    void askRemoveServiceAndQuit();

    void setupEnvManager();
    void setupConfManager();
    void setupConfRuleManager();
    void setupConfGroupManager();
    void setupConfSpeedLimitManager();
    void setupConfProxyManager();
    void setupConfBindManager();
    void setupProxyManager();
    void setupConfZoneManager();
    void setupDnsManager();
    void setupQuotaManager();
    void setupStatManager();
    void setupTaskManager();
    void setupServiceInfoManager();
    void setupWindowManager();

    void loadConf();

    bool setupDriverConf();
    void updateDriverCountries();
    void updateDriverZones(const ZonesData &zones);
    void updateDriverConf(bool onlyFlags = false);

    void updateLogManager(bool active);
    void updateStatManager(bool active);
    void startProxyRelay();
    void stopProxyRelay();

private:
    bool m_initialized : 1 = false;
    bool m_driverBlockedWarned : 1 = false;

    void *m_instanceMutex = nullptr;
};

#endif // FORTMANAGER_H
