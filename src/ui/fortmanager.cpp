#include "fortmanager.h"

#include <QApplication>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QThreadPool>

#include <fort_version.h>

#include <activity/activitymanager.h>
#include <appinfo/appfilemanager.h>
#include <appinfo/appinfocache.h>
#include <conf/confbindmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <conf/proxy.h>
#include <control/controlmanager.h>
#include <dns/dnsclientmanager.h>
#include <dns/dnsmanager.h>
#include <driver/drivercommon.h>
#include <form/dialog/dialogutil.h>
#include <form/dialog/passworddialog.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <hostinfo/hostinfocache.h>
#include <manager/envmanager.h>
#include <manager/hotkeymanager.h>
#include <manager/logger.h>
#include <manager/nativeeventfilter.h>
#include <manager/servicemanager.h>
#include <manager/translationmanager.h>
#include <model/bindlistmodel.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <model/scenariolistmodel.h>
#include <model/speedlimitlistmodel.h>
#include <model/timeperiodlistmodel.h>
#include <model/zonelistmodel.h>
#include <proxy/proxymanager.h>
#include <rpc/activitymanagerrpc.h>
#include <rpc/appinfomanagerrpc.h>
#include <rpc/autoupdatemanagerrpc.h>
#include <rpc/confappmanagerrpc.h>
#include <rpc/confbindmanagerrpc.h>
#include <rpc/confgroupmanagerrpc.h>
#include <rpc/confmanagerrpc.h>
#include <rpc/confproxymanagerrpc.h>
#include <rpc/confpublishermanagerrpc.h>
#include <rpc/confrulemanagerrpc.h>
#include <rpc/confscenariomanagerrpc.h>
#include <rpc/confspeedlimitmanagerrpc.h>
#include <rpc/conftimeperiodmanagerrpc.h>
#include <rpc/confzonemanagerrpc.h>
#include <rpc/conntrafmanagerrpc.h>
#include <rpc/dberrormanagerrpc.h>
#include <rpc/dnsmanagerrpc.h>
#include <rpc/drivermanagerrpc.h>
#include <rpc/logmanagerrpc.h>
#include <rpc/pendingconnmanagerrpc.h>
#include <rpc/proxymanagerrpc.h>
#include <rpc/quotamanagerrpc.h>
#include <rpc/reportmanagerrpc.h>
#include <rpc/rpcmanager.h>
#include <rpc/serviceinfomanagerrpc.h>
#include <rpc/statconnmanagerrpc.h>
#include <rpc/statmanagerrpc.h>
#include <rpc/taskmanagerrpc.h>
#include <rpc/virustotalmanagerrpc.h>
#include <rpc/windowmanagerfake.h>
#include <sqlite/sqlitedb.h>
#include <stat/conntrafmanager.h>
#include <task/taskinfozonedownloader.h>
#include <theme/iconsettings.h>
#include <user/iniuser.h>
#include <user/usersettings.h>
#include <util/dateutil.h>
#include <util/filesecurityutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>
#include <util/net/myipfetcher.h>
#include <util/osutil.h>
#include <util/startuputil.h>
#include <virustotal/virustotalmanager.h>

using namespace Fort;

namespace {

const QLoggingCategory LC("fortManager");

bool canInstallDriver(FortSettings *settings)
{
    const bool canInstallDriver = (settings->canInstallDriver() || settings->isPortable());
    const bool isAdmin = settings->isUserAdmin();

    return (canInstallDriver && isAdmin);
}

quint32 installService()
{
    // The portable installation has no installer to install the driver
    if (FortSettings::isPortable()) {
        DriverManager::checkReinstallDriver();
    }

    return StartupUtil::installService();
}

void uninstallService()
{
    StartupUtil::uninstallService();

    if (FortSettings::isPortable()) {
        DriverManager::uninstallDriver();
    }
}

bool hasProxyConf(bool onlyFlags)
{
    if (Fort::conf().proxyEnabled())
        return true;

    // The Proxies are read by the full updates only: the flags' ones are frequent
    if (onlyFlags)
        return false;

    bool hasProxies = false;

    Fort::confProxyManager()->walkProxies([&](const Proxy &) {
        hasProxies = true;
        return false; // stop
    });

    return hasProxies;
}

void warnProxyUnsupported(bool onlyFlags)
{
    static bool warned = false;

    if (Proxy::isSupported() || warned)
        return;

    if (hasProxyConf(onlyFlags)) {
        warned = true;
        qCWarning(LC) << "Proxies are configured, but they require Windows 8 or newer:"
                         " the connections go directly, not through the proxies!";
    }
}

inline void setupMasterServices(IocContainer *ioc, const FortSettings *settings)
{
    ioc->setService(new ConfManager(settings->confFilePath()));
    ioc->setService(new ConfAppManager());
    ioc->setService(new ConfPublisherManager());
    ioc->setService(new ConfRuleManager());
    ioc->setService(new ConfZoneManager());
    ioc->setService(new ConfTimePeriodManager());
    ioc->setService(new ConfGroupManager());
    ioc->setService(new ConfSpeedLimitManager());
    ioc->setService(new ConfProxyManager());
    ioc->setService(new ConfBindManager());
    ioc->setService(new ConfScenarioManager());
    ioc->setService(new QuotaManager());
    ioc->setService(new StatManager(settings->statFilePath()));
    ioc->setService(new StatConnManager(settings->statConnFilePath()));
    ioc->setService(new PendingConnManager(settings->pendingConnFilePath()));
    ioc->setService(new ConnTrafManager(settings->historyFilePath()));
    ioc->setService(new AutoUpdateManager(settings->updatePath()));
    ioc->setService(new DriverManager());
    ioc->setService(new AppInfoManager(settings->cacheFilePath()));
    ioc->setService(new AppFileManager());
    ioc->setService(new DnsClientManager(settings->dnsHostsFilePath()));
#if !defined(FORT_WIN7_COMPAT)
    ioc->setService(new ProxyManager());
#endif
    ioc->setService(new ActivityManager(settings->activityFilePath()));
    ioc->setService(new LogManager());
    ioc->setService(new ServiceInfoManager());
    ioc->setService(new TaskManager());
    ioc->setService(new ReportManager());
    ioc->setService(new VirusTotalManager(settings->virusTotalFilePath()));
    ioc->setService(new DbErrorManager());
}

inline void setupClientServices(IocContainer *ioc, const FortSettings *settings)
{
    ioc->setService<ConfManager>(new ConfManagerRpc(settings->confFilePath()));
    ioc->setService<ConfAppManager>(new ConfAppManagerRpc());
    ioc->setService<ConfPublisherManager>(new ConfPublisherManagerRpc());
    ioc->setService<ConfRuleManager>(new ConfRuleManagerRpc());
    ioc->setService<ConfZoneManager>(new ConfZoneManagerRpc());
    ioc->setService<ConfTimePeriodManager>(new ConfTimePeriodManagerRpc());
    ioc->setService<ConfGroupManager>(new ConfGroupManagerRpc());
    ioc->setService<ConfSpeedLimitManager>(new ConfSpeedLimitManagerRpc());
    ioc->setService<ConfProxyManager>(new ConfProxyManagerRpc());
    ioc->setService<ConfBindManager>(new ConfBindManagerRpc());
    ioc->setService<ConfScenarioManager>(new ConfScenarioManagerRpc());
    ioc->setService<QuotaManager>(new QuotaManagerRpc());
    ioc->setService<StatManager>(new StatManagerRpc(settings->statFilePath()));
    ioc->setService<StatConnManager>(new StatConnManagerRpc(settings->statConnFilePath()));
    ioc->setService<PendingConnManager>(new PendingConnManagerRpc(settings->pendingConnFilePath()));
    ioc->setService<ConnTrafManager>(new ConnTrafManagerRpc(settings->historyFilePath()));
#if !defined(FORT_WIN7_COMPAT)
    ioc->setService<ProxyManager>(new ProxyManagerRpc());
#endif
    ioc->setService<AutoUpdateManager>(new AutoUpdateManagerRpc(settings->updatePath()));
    ioc->setService<DriverManager>(new DriverManagerRpc());
    ioc->setService<AppInfoManager>(
            new AppInfoManagerRpc(settings->cacheFilePath(), settings->noCache()));
    ioc->setService<ActivityManager>(new ActivityManagerRpc(settings->activityFilePath()));
    ioc->setService<LogManager>(new LogManagerRpc());
    ioc->setService<ServiceInfoManager>(new ServiceInfoManagerRpc());
    ioc->setService<TaskManager>(new TaskManagerRpc());
    ioc->setService<ReportManager>(new ReportManagerRpc());
    ioc->setService<VirusTotalManager>(new VirusTotalManagerRpc());
    ioc->setService<DbErrorManager>(new DbErrorManagerRpc());
    ioc->setService<DnsManager>(new DnsManagerRpc());
}

inline void setupServices(IocContainer *ioc, const FortSettings *settings)
{
    if (settings->isMaster()) {
        setupMasterServices(ioc, settings);
    } else {
        setupClientServices(ioc, settings);
    }

    // Without the service it only processes the commands of the control clients
    ioc->setService(new RpcManager());

    if (settings->isService()) {
        ioc->setService<WindowManager>(new WindowManagerFake());

        // For Service only
        ioc->setService(new DnsManager());
    } else {
        ioc->setService(new WindowManager());

        // For UI only
        ioc->setService(new HotKeyManager());
        ioc->setService(new UserSettings());
        ioc->setService(new IconSettings());
        ioc->setService(new TranslationManager());
        ioc->setService(new MyIpFetcher());
    }

    ioc->setService(new NativeEventFilter());
    ioc->setService(new AppInfoCache());
    ioc->setService(new HostInfoCache());
    ioc->setService(new ZoneListModel());
    ioc->setService(new GroupListModel());
    ioc->setService(new SpeedLimitListModel());
    ioc->setService(new ProxyListModel());
    ioc->setService(new BindListModel());
    ioc->setService(new TimePeriodListModel());
    ioc->setService(new ScenarioListModel());
}

}

FortManager::FortManager(QObject *parent) : QObject(parent) { }

FortManager::~FortManager()
{
    if (m_initialized) {
        closeDriver();
        checkStopDriver();

        emit aboutToDestroy();

        checkRemoveDriver();
    }

    deleteManagers();

    OsUtil::closeMutex(m_instanceMutex);
}

void FortManager::waitInstaller(const FortSettings &settings)
{
    if (settings.isService() || settings.hasControlCommand())
        return;

    OsUtil::waitRestartClients();
}

bool FortManager::checkRunningInstance(bool isService, bool isLaunch)
{
    bool isSingleInstance;
    m_instanceMutex =
            OsUtil::createMutex(isService ? "Global\\" APP_BASE : APP_BASE, isSingleInstance);
    if (isSingleInstance)
        return true;

    if (isService) {
        qCWarning(LC) << "Quit due Service is already running!";
    } else if (!isLaunch) {
        if (!controlManager()->postCommand(Control::CommandMain, { "show" })) {
            QMessageBox::warning(nullptr, QString(), tr("Application is already running!"));
        }
    }
    return false;
}

void FortManager::initialize()
{
    m_initialized = true;

    OsUtil::setCurrentThreadName("Main");

    setupThreadPool();
    setupLogger();
    setupProfile();

    createManagers();

    setupEnvManager();
    setupConfManager();
    setupConfRuleManager();
    setupConfGroupManager();
    setupConfSpeedLimitManager();
    setupConfProxyManager();
    setupConfBindManager();
    setupProxyManager();
    setupConfZoneManager();
    setupDnsManager();
    setupQuotaManager();
    setupStatManager();
    setupTaskManager();
    setupServiceInfoManager();
    setupWindowManager();

    checkReinstallDriver();
    checkStartService();
}

void FortManager::start()
{
    if (!setupDriver()) {
        checkDriverAccess();
    }

    loadConf();
}

void FortManager::setupThreadPool()
{
    QThreadPool::globalInstance()->setMaxThreadCount(16);
}

void FortManager::setupLogger()
{
    Logger *logger = Logger::instance();

    const auto settings = Fort::settings();

    logger->setIsPortable(settings->isPortable());
    logger->setIsService(settings->isService());
    logger->setHasService(settings->hasService());
    logger->setPath(settings->logsPath());
    logger->setForceDebug(settings->forceDebug());
}

void FortManager::setupProfile()
{
    const auto settings = Fort::settings();

    // The clients may not create the files in the service's profile, also when it is stopped
    SqliteDb::setWalPersistent(settings->hasService());

    if (settings->isProfileLinkRemoved()) {
        qCWarning(LC) << "Profile folder was a link, removed:" << settings->profilePath();
    }

    if (settings->isServiceProfilePath()) {
        FileSecurityUtil::protectDir(settings->profilePath());

        // Instead of the removed links
        settings->createPaths();
    }
}

void FortManager::updateLogger()
{
    const auto &ini = Fort::ini();

    Logger *logger = Logger::instance();

    logger->setDebug(ini.logDebug());
    logger->setConsole(ini.logConsole());
}

void FortManager::createManagers()
{
    IocContainer *ioc = IoCPinned();

    const auto settings = Fort::settings();

    setupServices(ioc, settings);

    // A client may receive the service's driver state while setting up
    setupDriverManager();

    if (settings->isMaster()) {
        // TODO: COMPAT: Remove after v4.1.0 (via v4.0.0)
        FileUtil::removeFile(settings->statFilePath() + "-block");
    }

    ioc->setUpAll();

    if (settings->isMaster()) {
        OsUtil::endRestartClients();
    }
}

void FortManager::deleteManagers()
{
    IocContainer *ioc = IoCPinned();

    ioc->tearDownAll();
    ioc->autoDeleteAll();
}

int FortManager::install(const char *arg)
{
    if (!arg)
        return 0;

    switch (arg[0]) {
    case 'b': { // "boot-filter"
        DriverCommon::provRegister(/*bootFilter=*/true); // Register booted provider
    } break;
    case 'p': { // "portable"
        FortManager::setupPortableResource();
        StartupUtil::setPortable(true);
    } break;
    case 'a': { // "auto-run"
        StartupUtil::setAutoRunMode(StartupUtil::StartupAllUsers);
    } break;
    case 's': { // "service"
        return int(installService());
    }
    case 'e': { // "explorer"
        StartupUtil::setExplorerIntegrated(true);
    } break;
    }

    return 0;
}

void FortManager::uninstall(const char *arg)
{
    if (arg && *arg == 's') { // "service"
        uninstallService();
        return;
    }

    StartupUtil::setExplorerIntegrated(false); // Remove Windows Explorer integration
    if (arg && *arg == 'e') // "explorer"
        return;

    // COMPAT: Remove Global Windows Explorer integration
    StartupUtil::clearGlobalExplorerIntegrated();

    StartupUtil::stopService(ServiceControlStopUninstall); // Quit clients & Stop service
    StartupUtil::uninstallService(); // Uninstall service

    DnsManager::revertUnqualifiedQuery(); // Revert the DNS value of a crashed service
    DnsManager::removeNrptRule(); // Remove the DNS forwarding of a crashed service

    if (!arg) { // !"most"
        StartupUtil::setAutoRunMode(StartupUtil::StartupDisabled); // Remove auto-run

        DriverCommon::provUnregister(); // Unregister booted provider
    }
}

bool FortManager::setServiceInstalled(bool install)
{
    if (!settings()->isUserAdmin()) {
        // Request the Administrator's rights
        if (!OsUtil::runAsAdmin(install ? "-i service" : "-u service"))
            return false;
    } else if (!install) {
        StartupUtil::uninstallService();
    } else if (StartupUtil::installService() != 0) {
        return false;
    }

    return (StartupUtil::isServiceInstalled() == install);
}

bool FortManager::installDriver()
{
    const bool hasService = settings()->hasService();

    if (hasService) {
        StartupUtil::stopService();
    } else {
        closeDriver();
    }

    driverManager()->reinstallDriver(settings()->logsPath());

    if (hasService) {
        StartupUtil::installService();
    } else {
        // Re-open the driver device and initialize it
        if (setupDriver()) {
            updateDriverConf();
        }
    }

    return true;
}

bool FortManager::removeDriver()
{
    closeDriver();

    driverManager()->uninstallDriver(settings()->logsPath());

    return true;
}

bool FortManager::setupDriver()
{
    auto driverManager = Fort::driverManager();

    if (!driverManager->openDevice())
        return false;

    if (!setupDriverConf()) {
        driverManager->closeDevice(DriverCommon::driverVersionErrorCode());
        return false;
    }

    return true;
}

void FortManager::closeDriver()
{
    updateLogManager(false);

    // Process the log read before its cancelling, else its flows' changes are lost on the stop
    QCoreApplication::sendPostedEvents(logManager(), QEvent::MetaCall);

    updateStatManager(false);

    driverManager()->closeDevice();

    QCoreApplication::sendPostedEvents(this);
}

void FortManager::setupDriverManager()
{
    if (settings()->isService())
        return;

    // Warn after the windows' initialization
    connect(driverManager(), &DriverManager::errorCodeChanged, this,
            &FortManager::checkDriverBlocked, Qt::QueuedConnection);
}

// Warns once till the driver is opened: the client's error code is reset by each lost connection
// to the service
void FortManager::checkDriverBlocked()
{
    if (driverManager()->isDeviceOpened()) {
        m_driverBlockedWarned = false;
        return;
    }

    if (m_driverBlockedWarned || !driverManager()->isDriverBlocked())
        return;

    m_driverBlockedWarned = true;

    showDriverBlockedWarning();
}

void FortManager::showDriverBlockedWarning()
{
    const QString text = tr("The Driver isn't started: Memory Integrity (HVCI) is enabled!")
            + "\n\n"
            + tr("Turn off the Memory Integrity in Windows Security: Device Security"
                 " > Core Isolation, then restart the computer.")
            + "\n\n" + "https://github.com/tnodir/fort/wiki/HVCI";

    windowManager()->showErrorBox(text);
}

void FortManager::checkStopDriver()
{
    if (!settings()->isService() || !serviceManager()->stopDriverRequested())
        return;

    if (!StartupUtil::stopDriverService()) {
        qCWarning(LC) << "Driver stop error:" << OsUtil::lastErrorCode();
    }
}

void FortManager::checkRemoveDriver()
{
    const auto settings = Fort::settings();

    if (!canInstallDriver(settings))
        return;

    if (settings->isService() || StartupUtil::isServiceInstalled())
        return;

    removeDriver();
}

void FortManager::checkReinstallDriver()
{
    const auto settings = Fort::settings();

    if (!settings->hasService() && canInstallDriver(settings)) {
        driverManager()->checkReinstallDriver(settings->logsPath());
    }
}

void FortManager::checkStartService()
{
    const auto settings = Fort::settings();

    if (settings->isMaster() || StartupUtil::isServiceRunning())
        return;

    const bool canStartService = settings->canStartService();
    const bool isAdmin = settings->isUserAdmin();

    if (canStartService && isAdmin) {
        StartupUtil::startService();
    }
}

void FortManager::checkDriverAccess()
{
    const auto settings = Fort::settings();

    const bool hasService = settings->hasService();
    const bool isAdmin = settings->isUserAdmin();

    if (hasService || isAdmin)
        return;

    // The service can't start the driver either
    if (driverManager()->isDriverBlocked())
        return;

    // Ask after the windows' initialization
    QMetaObject::invokeMethod(this, &FortManager::askInstallService, Qt::QueuedConnection);
}

void FortManager::askInstallService()
{
    const QString text = tr("Run Fort Firewall as Administrator or install its Windows Service"
                            " to access the Driver!")
            + "\n\n" + tr("Install the Windows Service now?");

    windowManager()->showConfirmBox(
            this,
            [&] {
                if (setServiceInstalled(true)) {
                    OsUtil::restart();
                }
            },
            text);
}

void FortManager::quitProgram()
{
    // The portable installation's Service is removed on request
    if (canAskRemoveService()) {
        askRemoveServiceAndQuit();
        return;
    }

    if (iniUser().confirmQuit()) {
        windowManager()->showConfirmBox(
                this, [&] { windowManager()->quit(); },
                tr("Are you sure you want to quit the program?"));
    } else {
        windowManager()->quit();
    }
}

bool FortManager::canAskRemoveService() const
{
    const auto settings = Fort::settings();

    // The Service is installed as Administrator from a non-admin portable UI
    if (settings->isUserAdmin())
        return false;

    return settings->isPortable() && StartupUtil::isServiceInstalled();
}

void FortManager::askRemoveServiceAndQuit()
{
    windowManager()->showChoiceBox(this,
            [&](int button) {
                if (button == QMessageBox::Cancel)
                    return;

                // The UAC prompt may be cancelled
                if (button == QMessageBox::Yes && !setServiceInstalled(false))
                    return;

                windowManager()->quit();
            },
            { .icon = QMessageBox::Question,
                    .buttons = QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                    .text = tr("Remove the Windows Service and the Driver before quitting?") });
}

void FortManager::setupEnvManager()
{
    auto envManager = Fort::envManager();

    connect(nativeEventFilter(), &NativeEventFilter::environmentChanged, envManager,
            &EnvManager::onEnvironmentChanged);

    connect(envManager, &EnvManager::environmentUpdated, this, [&] { updateDriverConf(); });
}

void FortManager::setupConfManager()
{
    auto confManager = Fort::confManager();

    connect(confManager, &ConfManager::imported, this, [&] {
        // Close the windows as on quit and show them as on start
        windowManager()->closeAllWindows(/*isAppQuitting=*/true);
        windowManager()->initialize();

        // The Rules, Groups and Speed Limits are written to the driver on its setup only,
        // the Zones by their task
        if (confAppManager()->canUpdateDriverConf()) {
            confRuleManager()->updateDriverRules();
            confGroupManager()->updateDriverGroups();
            confSpeedLimitManager()->updateDriverSpeedLimits();
        }
    });

    connect(confManager, &ConfManager::confChanged, this, [&](bool onlyFlags, uint editedFlags) {
        if ((editedFlags & FirewallConf::IniEdited) != 0) {
            updateLogger();
        }

        if (!onlyFlags || (editedFlags & FirewallConf::FlagsEdited) != 0) {
            updateDriverConf(onlyFlags);
        }
    });
}

void FortManager::setupConfRuleManager()
{
    connect(confRuleManager(), &ConfRuleManager::ruleRemoved, this,
            [&](int /*ruleId*/, int appRulesCount) {
                if (appRulesCount > 0) {
                    updateDriverConf(); // Update all apps
                }
            });
}

void FortManager::setupConfGroupManager()
{
    // The deleted Group's id can be reused: clear it from the driver's apps
    connect(confGroupManager(), &ConfGroupManager::groupRemoved, this, [&] { updateDriverConf(); });
}

void FortManager::setupConfSpeedLimitManager()
{
    // The deleted Speed Limit's id can be reused: clear it from the driver's apps
    connect(confSpeedLimitManager(), &ConfSpeedLimitManager::speedLimitRemoved, this,
            [&] { updateDriverConf(); });
}

void FortManager::setupConfProxyManager()
{
    auto confProxyManager = Fort::confProxyManager();

    // The deleted Proxy's id can be reused: clear it from the driver's apps, unless the default
    // Proxy's reset did it
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this,
            [&](quint8 /*proxyId*/, bool defaultReset) {
                if (!defaultReset) {
                    updateDriverConf();
                }
            });

    connect(confProxyManager, &ConfProxyManager::proxyMasksChanged, this,
            [&] { updateDriverConf(); });
}

void FortManager::setupConfBindManager()
{
    auto confBindManager = Fort::confBindManager();

    // The deleted Bind's id can be reused: clear it from the driver's apps
    connect(confBindManager, &ConfBindManager::bindRemoved, this, [&] { updateDriverConf(); });

    connect(confBindManager, &ConfBindManager::driverBindsChanged, this,
            [&] { updateDriverConf(); });
}

void FortManager::setupProxyManager()
{
    auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return;

    // The changed relay ports are written with the whole conf
    connect(proxyManager, &ProxyManager::relayPortsChanged, this, [&] { updateDriverConf(); });

    connect(proxyManager, &ProxyManager::relayErrorOccurred, this, [proxyManager] {
        windowManager()->showTrayMessage(
                tr("Proxy relay error: %1").arg(proxyManager->status().errorMessage),
                tray::MessageProxyRelay);
    });
}

void FortManager::setupConfZoneManager()
{
    // The deleted Zone's id can be reused: clear it from the driver's address lists, apps, proxies,
    // rules and Zones with their runtime IPs (ConfZoneManager's earlier connection clears the
    // address lists in the conf, ConfProxyManager's one re-reads the proxies' masks,
    // ZoneListModel's one removes the Zone from the model)
    connect(confZoneManager(), &ConfZoneManager::zoneRemoved, this, [&] {
        if (!confAppManager()->canUpdateDriverConf())
            return;

        updateDriverConf();
        confRuleManager()->updateDriverRules();
        updateDriverZones(taskManager()->taskInfoZoneDownloader()->loadZonesData());
    });
}

void FortManager::setupDnsManager()
{
    auto dnsManager = Fort::dnsManager();
    if (!dnsManager)
        return;

    connect(dnsManager, &DnsManager::http3ServerIpsChanged, this, [&] { updateDriverConf(); });
}

void FortManager::setupQuotaManager()
{
    connect(quotaManager(), &QuotaManager::alert, this, [&](qint8 alertType) {
        windowManager()->showInfoBox(QuotaManager::alertTypeText(alertType), tr("Quota Alert"));
    });
}

void FortManager::setupStatManager()
{
    // The long-lived connections are optimized daily
    connect(statManager(), &StatManager::dayChanged, this, [&] {
        confManager()->sqliteDb()->optimize();
        statManager()->sqliteDb()->optimize();
        statConnManager()->optimizeDb();
        pendingConnManager()->optimizeDb();
        appInfoManager()->optimizeDb();
    });
}

void FortManager::setupTaskManager()
{
    auto taskManager = Fort::taskManager();

    connect(taskManager, &TaskManager::appVersionDownloaded, this, [&](const QString &version) {
        windowManager()->showTrayMessage(
                tr("New version v%1 available!").arg(version), tray::MessageNewVersion);
    });

    connect(taskManager, &TaskManager::zonesDownloaded, this, [&](const QStringList &zoneNames) {
        windowManager()->showTrayMessage(
                tr("Zone Addresses Updated: %1.").arg(zoneNames.join(", ")), tray::MessageZones);
    });

    connect(taskManager, &TaskManager::zonesUpdated, confZoneManager(),
            &ConfZoneManager::updateDriverZones);

    connect(taskManager, &TaskManager::countriesUpdated, this,
            &FortManager::updateDriverCountries);

    connect(taskManager, &TaskManager::taskDoubleClicked, this, [&](qint8 taskType) {
        auto windowManager = Fort::windowManager();

        switch (taskType) {
        case TaskInfo::UpdateChecker: {
            windowManager->showUpdatesWindow();
        } break;
        case TaskInfo::ZoneDownloader: {
            windowManager->showZonesWindow();
        } break;
        case TaskInfo::AppPurger: {
            windowManager->showProgramsWindow();
        } break;
        }
    });
}

void FortManager::setupServiceInfoManager()
{
    connect(serviceInfoManager(), &ServiceInfoManager::servicesStarted, confManager(),
            &ConfManager::updateDriverServices);
}

void FortManager::setupWindowManager()
{
    connect(windowManager(), &WindowManager::requestQuit, this, &FortManager::quitProgram);
}

void FortManager::processRestartRequired(const QString &info)
{
    qCDebug(LC) << "Restart required:" << info;

    if (settings()->isService()) {
        serviceManager()->restart();
    } else {
        OsUtil::restart();
    }
}

void FortManager::loadConf()
{
    auto confManager = Fort::confManager();
    const auto settings = Fort::settings();

    // Validate migration
    if (!confManager->checkCanMigrate(settings)) {
        exit(-1); // Exit the program
    }

    qCDebug(LC) << "Started as"
                << (settings->isService()                   ? "Service"
                                   : settings->hasService() ? "Client"
                                                            : "Program");

    confManager->load();
}

bool FortManager::setupDriverConf()
{
    auto confManager = Fort::confManager();

    if (!confManager->validateDriver())
        return false;

    // Services
    confManager->updateServices();

    // Countries
    updateDriverCountries();

    // Zones
    updateDriverZones(taskManager()->taskInfoZoneDownloader()->zones());

    // Rules
    confRuleManager()->updateDriverRules();

    // Groups
    confGroupManager()->updateDriverGroups();

    // Speed Limits
    confSpeedLimitManager()->updateDriverSpeedLimits();

    return true;
}

void FortManager::updateDriverCountries()
{
    QByteArray buf = FileUtil::readFileData(settings()->countryTableFilePath());
    if (buf.isEmpty())
        return;

    auto driverManager = Fort::driverManager();

    if (!driverManager->writeCountries(buf)) {
        qCWarning(LC) << "Update driver countries error:" << driverManager->errorMessage();
    }
}

void FortManager::updateDriverZones(const ZonesData &zones)
{
    confZoneManager()->updateDriverZones(
            zones.dataZonesMask, zones.enabledMask, zones.dataSize, zones.zonesData);
}

void FortManager::updateDriverConf(bool onlyFlags)
{
    auto confAppManager = Fort::confAppManager();

    if (!confAppManager->canUpdateDriverConf())
        return;

    updateLogManager(false);

    warnProxyUnsupported(onlyFlags);

    // The relay listens before the driver redirects to it and stops after
    const bool proxyEnabled = Fort::conf().proxyEnabled();
    if (proxyEnabled) {
        startProxyRelay();
    }

    const bool ok = confAppManager->updateDriverConf(onlyFlags);
    if (ok) {
        updateStatManager(true);
    }

    if (!proxyEnabled) {
        stopProxyRelay();
    }

    updateLogManager(true);
}

void FortManager::updateLogManager(bool active)
{
    logManager()->setActive(active);
}

void FortManager::updateStatManager(bool active)
{
    statManager()->setActive(active);
}

void FortManager::startProxyRelay()
{
    auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (proxyManager) {
        proxyManager->startRelay();
    }
}

void FortManager::stopProxyRelay()
{
    auto proxyManager = Fort::proxyManager();
    if (proxyManager) {
        proxyManager->stopRelay();
    }
}

void FortManager::setupPortableResource()
{
    Q_INIT_RESOURCE(fort_readme);
}

void FortManager::setupResources()
{
    Q_INIT_RESOURCE(activity_migrations);
    Q_INIT_RESOURCE(appinfo_migrations);
    Q_INIT_RESOURCE(conf_migrations);
    Q_INIT_RESOURCE(conf_rule);
    Q_INIT_RESOURCE(conf_zone);
    Q_INIT_RESOURCE(dns_migrations);
    Q_INIT_RESOURCE(dns_provider);
    Q_INIT_RESOURCE(stat_migrations);
    Q_INIT_RESOURCE(virustotal_migrations);

    Q_INIT_RESOURCE(fort_flags);
    Q_INIT_RESOURCE(fort_icons);
    Q_INIT_RESOURCE(fort_scripts);
}
