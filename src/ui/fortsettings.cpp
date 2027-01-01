#include "fortsettings.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>

#include <algorithm>

#include <fort_version.h>

#include <conf/firewallconf.h>
#include <control/control.h>
#include <form/dialog/dialogutil.h>
#include <manager/envmanager.h>
#include <qtcompat.h>
#include <util/consoleoutput.h>
#include <util/dateutil.h>
#include <util/filesecurityutil.h>
#include <util/fileutil.h>
#include <util/osutil.h>
#include <util/startuputil.h>
#include <util/stringutil.h>

namespace {

bool g_isPortable = false;

inline constexpr int unlockMinutesList[] = { 5, 10, 30, 60 };

QString pathSlash(const QString &path)
{
    return FileUtil::pathSlash(FileUtil::absolutePath(path));
}

QString expandPath(const QString &path, EnvManager *envManager = nullptr)
{
    const auto expPath = envManager ? envManager->expandString(path) : path;
    return pathSlash(expPath);
}

// The values of an older version's conf, which isn't a new one
QVariantMap oldConfValues(int version)
{
    QVariantMap values;

    // COMPAT: v3.20.9: No initial Auto-Learn
    if (version < 0x032009) {
        values["conf/initialAutoLearnSeconds"] = 0;
    }

    // COMPAT: v3.22.4: No Setup Wizard
    if (version < 0x032204) {
        values["conf/setupWizardShown"] = true;
    }

    return values;
}

// Processed by main() before the parser: added for the help only
void addInstallOptions(QCommandLineParser &parser)
{
    parser.addOption({ "u",
            "Uninstall the service, Explorer integration, auto-run and boot filter."
            " Only the service or Explorer integration by the next argument \"service\" or"
            " \"explorer\"; all but auto-run and boot filter by \"most\"."
            " Must be the first argument." });

    parser.addOption({ "i",
            "Install the component: service, auto-run, explorer, portable or boot-filter."
            " Must be the first argument.",
            "component" });

    parser.addOption({ "s", "Stop the service (by the installer). Must be the first argument." });
}

// The argument is the option itself: "-h", "--help"
bool isOptionArg(const QString &arg, const QCommandLineOption &option)
{
    const QStringList names = option.names();

    return std::any_of(names.begin(), names.end(),
            [&](const QString &name) { return arg == (name.size() > 1 ? "--" : "-") + name; });
}

void showHelp(QCommandLineParser &parser)
{
    if (ConsoleOutput::hasConsoleOutput()) {
        parser.showHelp();
    }

    const QString wikiUrl = APP_WIKI_URL "/Fort-Firewall-User-Guide#command-line";
    const QString text = "<pre>" + parser.helpText().toHtmlEscaped() + "</pre>"
            + StringUtil::linkText(wikiUrl, wikiUrl);

    auto box = DialogUtil::createMessageBox({
            .icon = QMessageBox::Information,
            .buttons = QMessageBox::Ok,
            .text = text,
    });

    box->setTextFormat(Qt::RichText);
    box->exec();

    ::exit(0);
}

}

FortSettings::FortSettings(QObject *parent) : Settings(parent), m_iniOpt(this)
{
    setupPasswordUnlockTimer();
}

QString FortSettings::confFilePath() const
{
    return profilePath() + APP_BASE + ".config";
}

QString FortSettings::countryTableFilePath() const
{
    return profilePath() + "country.bin";
}

QString FortSettings::statFilePath() const
{
    return statPath() + APP_BASE + ".stat";
}

QString FortSettings::statConnFilePath() const
{
    return statFilePath() + "-conn";
}

QString FortSettings::pendingConnFilePath() const
{
    // Not prefixed by statConnFilePath(): its DB's files are removed by the prefix
    return statFilePath() + "-pending";
}

QString FortSettings::historyFilePath() const
{
    return statFilePath() + "-history";
}

QString FortSettings::activityFilePath() const
{
    return statFilePath() + "-activity";
}

QString FortSettings::cacheFilePath() const
{
    return noCache() ? ":memory:" : cachePath() + "appinfo.db";
}

QString FortSettings::hostZonesFilePath() const
{
    return noCache() ? ":memory:" : cachePath() + "hosts.db";
}

QString FortSettings::dnsHostsFilePath() const
{
    return noCache() ? QString() : cachePath() + "dns-hosts.bin";
}

QString FortSettings::virusTotalFilePath() const
{
    return noCache() ? ":memory:" : cachePath() + "virustotal.db";
}

QString FortSettings::passwordUnlockedTillText() const
{
    if (m_passwordUnlockTimer.isActive()) {
        const QTime tillTime =
                DateUtil::currentTime().addMSecs(m_passwordUnlockTimer.remainingTime());
        return QLocale().toString(tillTime, QLocale::ShortFormat);
    }

    if (passwordUnlockType() == UnlockDisabled)
        return QString();

    return unlockTypeStrings().at(passwordUnlockType());
}

void FortSettings::setPassword(const QString &password)
{
    setPasswordHash(StringUtil::cryptoHash(password));
}

bool FortSettings::checkPassword(const QString &password) const
{
    return StringUtil::cryptoHash(password) == passwordHash();
}

bool FortSettings::isPasswordRequired() const
{
    return hasPassword() && !passwordChecked();
}

void FortSettings::setPasswordTemporaryChecked(bool checked)
{
    m_passwordTemporaryChecked = checked;
}

void FortSettings::setPasswordChecked(bool checked, UnlockType unlockType)
{
    if (m_passwordChecked == checked && m_passwordUnlockType == unlockType)
        return;

    m_passwordChecked = checked;
    m_passwordUnlockType = checked ? unlockType : UnlockDisabled;

    startPasswordUnlockTimer();

    emit passwordCheckedChanged();
}

void FortSettings::resetCheckedPassword(UnlockType unlockType)
{
    if (unlockType != UnlockDisabled && unlockType != m_passwordUnlockType)
        return;

    setPasswordChecked(false);
}

void FortSettings::setupPasswordUnlockTimer()
{
    m_passwordUnlockTimer.setSingleShot(true);

    connect(&m_passwordUnlockTimer, &QTimer::timeout, this, [&] { setPasswordChecked(false); });
}

void FortSettings::startPasswordUnlockTimer()
{
    const int minutes = unlockTypeMinutes(m_passwordUnlockType);
    if (minutes <= 0) {
        m_passwordUnlockTimer.stop();
        return;
    }

    m_passwordUnlockTimer.start(std::chrono::minutes(minutes));
}

void FortSettings::setupGlobal()
{
    const QFileInfo appFileInfo(FileUtil::nativeAppFilePath());

    // Set working directory
    m_initialCurrentPath = FileUtil::currentDirectory();
    FileUtil::setCurrentDirectory(appFileInfo.path());

    // Is portable?
    g_isPortable = FileUtil::fileExists(appFileInfo.path() + "/README.portable");

    // Global settings from program's binary directory
    const QSettings settings(appFileInfo.filePath() + ".ini", QSettings::IniFormat);

    setupGlobalDpi(settings);

    m_isUserAdmin = OsUtil::isUserAdmin();

    m_noCache = settings.value("global/noCache").toBool();
    m_forceDebug = settings.value("global/forceDebug").toBool();
    m_canInstallDriver = settings.value("global/canInstallDriver").toBool();
    m_canStartService = settings.value("global/canStartService").toBool();
    m_checkProfileOnline = settings.value("global/checkProfileOnline").toBool();
    m_defaultLanguage = settings.value("global/defaultLanguage").toString();

    m_profilePath = settings.value("global/profileDir").toString();
    m_statPath = settings.value("global/statDir").toString();
    m_cachePath = settings.value("global/cacheDir").toString();
    m_userPath = settings.value("global/userDir").toString();
    m_logsPath = settings.value("global/logsDir").toString();
    m_updatePath = settings.value("global/updateDir").toString();
}

void FortSettings::setupGlobalDpi(const QSettings &settings)
{
    // High-DPI scale factor rounding policy
    const auto dpiPolicy = settings.value("global/dpiPolicy").toString();
    if (!dpiPolicy.isEmpty()) {
        qputenv("QT_SCALE_FACTOR_ROUNDING_POLICY", dpiPolicy.toLatin1());
    }

    // High-DPI scale factor
    const auto scaleFactor = settings.value("global/scaleFactor").toString();
    if (!scaleFactor.isEmpty()) {
        qputenv("QT_SCALE_FACTOR", scaleFactor.toLatin1());
    }
}

void FortSettings::initialize(EnvManager *envManager)
{
    m_hasService = isService() || StartupUtil::isServiceInstalled();

    setupPaths(envManager);

    // Before any file of the profile is read or written
    if (isServiceProfilePath()) {
        m_isProfileLinkRemoved = FileSecurityUtil::removeDirLink(profilePath());
    }

    createPaths();

    setupIni(profilePath() + APP_BASE + ".ini");
}

void FortSettings::parseArguments(
        QCommandLineParser &parser, const QStringList &args, const QCommandLineOption &helpOption)
{
    const bool ok = parser.parse(args);

    const bool isHelp = ok && parser.isSet(helpOption);

    const bool isStopped = !ok || isHelp;

    // The control command's caller reads its output, not a message box
    if (isStopped && parser.isSet("control")) {
        m_argumentsError = parser.errorText();
        return;
    }

    // Errors, the version and "--help-all" are processed by the parser
    if (isHelp) {
        showHelp(parser);
    }

    parser.process(args);
}

void FortSettings::processProfileOption(
        const QCommandLineParser &parser, const QCommandLineOption &profileOption)
{
    // Profile Path
    if (parser.isSet(profileOption)) {
        m_profilePath = parser.value(profileOption);
    }
}

void FortSettings::processStatOption(
        const QCommandLineParser &parser, const QCommandLineOption &statOption)
{
    // Statistics Path
    if (parser.isSet(statOption)) {
        m_statPath = parser.value(statOption);
    }
}

void FortSettings::processCacheOption(
        const QCommandLineParser &parser, const QCommandLineOption &cacheOption)
{
    // Cache Path
    if (parser.isSet(cacheOption)) {
        m_cachePath = parser.value(cacheOption);
    }
}

void FortSettings::processLogsOption(
        const QCommandLineParser &parser, const QCommandLineOption &logsOption)
{
    // Logs Path
    if (parser.isSet(logsOption)) {
        m_logsPath = parser.value(logsOption);
    }
}

void FortSettings::processOutputOption(
        const QCommandLineParser &parser, const QCommandLineOption &outputOption)
{
    // Output Path
    if (parser.isSet(outputOption)) {
        m_outputPath = parser.value(outputOption);
    }
}

void FortSettings::processJsonOption(
        const QCommandLineParser &parser, const QCommandLineOption &jsonOption)
{
    // JSON Output, of the error too when the option is placed before the command
    if (parser.isSet(jsonOption) || parser.value("control") == "--json") {
        m_isJson = true;
    }
}

void FortSettings::processPasswordStdinOption(
        const QCommandLineParser &parser, const QCommandLineOption &passwordStdinOption)
{
    // Password by the Standard Input
    if (parser.isSet(passwordStdinOption)) {
        m_isPasswordStdin = true;
    }
}

void FortSettings::processNoCacheOption(
        const QCommandLineParser &parser, const QCommandLineOption &noCacheOption)
{
    // No Cache
    if (parser.isSet(noCacheOption)) {
        m_noCache = true;
    }
}

void FortSettings::processNoSplashOption(
        const QCommandLineParser &parser, const QCommandLineOption &noSplashOption)
{
    // No Splash
    if (parser.isSet(noSplashOption)) {
        m_noSplash = true;
    }
}

void FortSettings::processLangOption(
        const QCommandLineParser &parser, const QCommandLineOption &langOption)
{
    // Default Language
    if (parser.isSet(langOption)) {
        m_defaultLanguage = parser.value(langOption);
    }
}

void FortSettings::processLaunchOption(
        const QCommandLineParser &parser, const QCommandLineOption &launchOption)
{
    // Launched by Installer
    if (parser.isSet(launchOption)) {
        m_isLaunch = true;
    }
}

void FortSettings::processServiceOption(
        const QCommandLineParser &parser, const QCommandLineOption &serviceOption)
{
    // Is service
    if (parser.isSet(serviceOption)) {
        m_isService = true;
    }
}

void FortSettings::processControlOption(
        const QCommandLineParser &parser, const QCommandLineOption &controlOption)
{
    // Control command
    m_hasControlCommand = parser.isSet(controlOption);
    m_controlCommand = parser.value(controlOption);
}

void FortSettings::processControlHelpOption(
        const QCommandLineParser &parser, const QCommandLineOption &helpOption)
{
    // "-c -h [<command>]"
    if (isOptionArg(m_controlCommand, helpOption)) {
        m_controlCommand = Control::helpCommandName;
    }

    // "-c <command> -h"
    if (m_controlCommand != Control::helpCommandName && parser.isSet(helpOption)) {
        m_args = QStringList { m_controlCommand };
        m_controlCommand = Control::helpCommandName;
    }
}

void FortSettings::processOtherOptions(const QCommandLineParser &parser)
{
    // Other Arguments
    m_args = parser.positionalArguments();
}

void FortSettings::processArguments(const QStringList &args)
{
    QCommandLineParser parser;

    const QCommandLineOption profileOption(
            { "p", "profile" }, "Directory to store settings.", "folder");
    parser.addOption(profileOption);

    const QCommandLineOption statOption(
            "stat", "Directory to store statistics. Default: the profile's one.", "folder");
    parser.addOption(statOption);

    const QCommandLineOption cacheOption("cache",
            "Directory to store cache. Default: \"cache\" in the profile's one.", "folder");
    parser.addOption(cacheOption);

    const QCommandLineOption logsOption("logs",
            "Directory to store logs and crash dumps. Default: \"logs\" in the user settings' one.",
            "folder");
    parser.addOption(logsOption);

    const QCommandLineOption outputOption(
            "o", "Write the control command's output to the file.", "file");
    parser.addOption(outputOption);

    const QCommandLineOption jsonOption("json", "Write the control command's output as JSON.");
    parser.addOption(jsonOption);

    const QCommandLineOption passwordStdinOption("password-stdin",
            "Read the control command's password from the first line of the standard input.");
    parser.addOption(passwordStdinOption);

    addInstallOptions(parser);

    const QCommandLineOption noCacheOption(
            "no-cache", "Keep programs' names and icons in memory only, not on disk.");
    parser.addOption(noCacheOption);

    const QCommandLineOption noSplashOption("no-splash", "Don't show Splash screen on startup.");
    parser.addOption(noSplashOption);

    const QCommandLineOption langOption(
            "lang", "Default language, used at first start.", "code", "en");
    parser.addOption(langOption);

    // TODO: COMPAT: Remove after v4.1.0 (via v4.0.0)
    QCommandLineOption restartedOption("restarted", "Launched by Installer.");
    restartedOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(restartedOption);

    const QCommandLineOption launchOption(
            "launch", "Launched by Installer: don't show the window of the running instance.");
    parser.addOption(launchOption);

    const QCommandLineOption serviceOption(
            "service", "Run as the Windows service (set in the service's command line).");
    parser.addOption(serviceOption);

    const QCommandLineOption controlOption(
            { "c", "control" }, "Control running instance by executing the command.", "command");
    parser.addOption(controlOption);

    parser.addVersionOption();
    const QCommandLineOption helpOption = parser.addHelpOption();

    parseArguments(parser, args, helpOption);

    processProfileOption(parser, profileOption);
    processStatOption(parser, statOption);
    processCacheOption(parser, cacheOption);
    processLogsOption(parser, logsOption);
    processOutputOption(parser, outputOption);
    processJsonOption(parser, jsonOption);
    processPasswordStdinOption(parser, passwordStdinOption);
    processNoCacheOption(parser, noCacheOption);
    processNoSplashOption(parser, noSplashOption);
    processLangOption(parser, langOption);
    processLaunchOption(parser, restartedOption);
    processLaunchOption(parser, launchOption);
    processServiceOption(parser, serviceOption);
    processControlOption(parser, controlOption);
    processOtherOptions(parser);

    if (hasControlCommand()) {
        processControlHelpOption(parser, helpOption);
    }
}

void FortSettings::setupPaths(EnvManager *envManager)
{
    // Profile Path
    if (m_profilePath.isEmpty()) {
        m_isDefaultProfilePath = true;
        m_profilePath = defaultProfilePath(hasService());
    } else {
        m_profilePath = expandPath(m_profilePath, envManager);
    }

    // Statistics Path
    if (m_statPath.isEmpty()) {
        m_statPath = m_profilePath;
    } else {
        m_statPath = expandPath(m_statPath, envManager);
    }

    // Cache Path
    if (m_cachePath.isEmpty()) {
        m_cachePath = m_profilePath + "cache/";
    } else {
        m_cachePath = expandPath(m_cachePath, envManager);
    }

    // User Settings Path
    if (m_userPath.isEmpty()) {
        m_userPath = defaultProfilePath(isService());
    } else {
        m_userPath = expandPath(m_userPath, envManager);
    }

    // Logs Path
    if (m_logsPath.isEmpty()) {
        m_logsPath = m_userPath + "logs/";
    } else {
        m_logsPath = expandPath(m_logsPath, envManager);
    }

    // Update Path
    if (m_updatePath.isEmpty()) {
        m_updatePath = m_cachePath;
    } else {
        m_updatePath = expandPath(m_updatePath, envManager);
    }
}

void FortSettings::createPaths()
{
    FileUtil::makePath(profilePath());
    FileUtil::makePath(statPath());
    FileUtil::makePath(logsPath());
    if (!noCache()) {
        FileUtil::makePath(cachePath());
    }
    FileUtil::makePath(userPath());

    // Remove old cache file
    // TODO: COMPAT: Remove after v4.1.0 (via v4.0.0)
    FileUtil::removeFile(cachePath() + "appinfocache.db");

    // Copy .ini to .user.ini
    // TODO: COMPAT: Remove after v4.1.0 (via v4.0.0)
    const QString iniUserPath = userPath() + APP_BASE + ".user.ini";
    if (!isService() && !FileUtil::fileExists(iniUserPath)) {
        FileUtil::copyFile(profilePath() + APP_BASE + ".ini", iniUserPath);
    }
}

bool FortSettings::isPortable()
{
    return g_isPortable;
}

QString FortSettings::defaultProfilePath(bool isService)
{
    // Is portable?
    if (isPortable()) {
        return FileUtil::appBinLocation() + "/Data/";
    }

    // Is service?
    if (isService) {
        return programDataPath();
    }

    return pathSlash(FileUtil::appConfigLocation());
}

QString FortSettings::programDataPath()
{
    return pathSlash(FileUtil::expandPath(QLatin1String("%ProgramData%\\") + APP_NAME));
}

void FortSettings::readConfIni(FirewallConf &conf) const
{
    ini()->beginGroup("confFlags");
    conf.setBootFilter(iniBool("bootFilter"));
    conf.setStealthMode(iniBool("stealthMode"));
    conf.setTraceEvents(iniBool("traceEvents"));
    conf.setFilterEnabled(iniBool("filterEnabled", true));
    conf.setFilterLocals(iniBool("filterLocals"));
    conf.setFilterLocalNet(iniBool("filterLocalNet"));
    conf.setBlockTraffic(iniBool("blockTraffic"));
    conf.setBlockLanTraffic(iniBool("blockLanTraffic"));
    conf.setBlockInetTraffic(iniBool("blockInetTraffic"));
    conf.setBlockDnsPorts(iniBool("blockDnsPorts"));
    conf.setAllowAllNew(iniBool("allowAllNew", true));
    conf.setAskToConnect(iniBool("askToConnect"));
    conf.setAskToConnectSeconds(iniUInt("askToConnectSeconds", DEFAULT_ASK_TO_CONNECT_SECONDS));
    conf.setGroupBlocked(iniBool("groupBlocked", true));
    conf.setSpeedLimiterEnabled(iniBool("speedLimiterEnabled", true));
    conf.setProxyEnabled(iniBool("proxyEnabled", false));
    conf.setDefaultProxy({
            .allPrograms = iniBool("defaultProxyAll"),
            .proxyId = quint8(iniUInt("defaultProxyId")),
    });
    conf.setDnsForwarderEnabled(iniBool("dnsForwarderEnabled", false));
    conf.setLogStat(iniBool("logStat", true));
    conf.setLogStatNoFilter(iniBool("logStatNoFilter", true));
    conf.setLogStatReinjected(iniBool("logStatReinjected"));
    conf.setLogApp(iniBool("logApp", true));
    conf.setLogAllowedConn(iniBool("logAllowedConn"));
    conf.setLogBlockedConn(iniBool("logBlockedConn", true));
    conf.setLogAlertedConn(iniBool("logAlertedConn"));
    conf.setLogDnsQueries(iniBool("logDnsQueries"));
    conf.setAppBlockAll(iniBool("appBlockAll", true));
    conf.setAppAllowAll(iniBool("appAllowAll"));
    conf.setScenarioId(iniUInt("scenarioId", Scenario::DefaultId));
    ini()->endGroup();

    ini()->beginGroup("stat");
    conf.setActivePeriodEnabled(iniBool("activePeriodEnabled"));
    conf.setActivePeriodId(iniUInt("activePeriodId"));
    ini()->endGroup();

    // Ini Options
    readConfIniOptions(iniOpt());
}

void FortSettings::readConfIniOptions(const IniOptions &ini) const
{
    // Check Password on Uninstall
    if (ini.checkPasswordOnUninstall()) {
        setCacheValue(passwordHashKey(), StartupUtil::registryPasswordHash());
    }
}

void FortSettings::writeConfIni(const FirewallConf &conf, IniOptions &iniOpt)
{
    bool changed = false;

    if (conf.flagsEdited()) {
        ini()->beginGroup("confFlags");
        setIniValue("bootFilter", conf.bootFilter());
        setIniValue("stealthMode", conf.stealthMode());
        setIniValue("traceEvents", conf.traceEvents());
        setIniValue("filterEnabled", conf.filterEnabled());
        setIniValue("filterLocals", conf.filterLocals());
        setIniValue("filterLocalNet", conf.filterLocalNet());
        setIniValue("blockTraffic", conf.blockTraffic());
        setIniValue("blockLanTraffic", conf.blockLanTraffic());
        setIniValue("blockInetTraffic", conf.blockInetTraffic());
        setIniValue("blockDnsPorts", conf.blockDnsPorts());
        setIniValue("allowAllNew", conf.allowAllNew());
        setIniValue("askToConnect", conf.askToConnect());
        setIniValue("askToConnectSeconds", conf.askToConnectSeconds());
        setIniValue("groupBlocked", conf.groupBlocked());
        setIniValue("speedLimiterEnabled", conf.speedLimiterEnabled());
        setIniValue("proxyEnabled", conf.proxyEnabled());
        setIniValue("defaultProxyAll", conf.defaultProxy().allPrograms);
        setIniValue("defaultProxyId", conf.defaultProxy().proxyId);
        setIniValue("dnsForwarderEnabled", conf.dnsForwarderEnabled());
        setIniValue("logStat", conf.logStat());
        setIniValue("logStatNoFilter", conf.logStatNoFilter());
        setIniValue("logStatReinjected", conf.logStatReinjected());
        setIniValue("logApp", conf.logApp());
        setIniValue("logAllowedConn", conf.logAllowedConn());
        setIniValue("logBlockedConn", conf.logBlockedConn());
        setIniValue("logAlertedConn", conf.logAlertedConn());
        setIniValue("logDnsQueries", conf.logDnsQueries());
        setIniValue("appBlockAll", conf.appBlockAll());
        setIniValue("appAllowAll", conf.appAllowAll());
        setIniValue("scenarioId", conf.scenarioId());
        ini()->endGroup();

        ini()->beginGroup("stat");
        setIniValue("activePeriodEnabled", conf.activePeriodEnabled());
        setIniValue("activePeriodId", conf.activePeriodId());
        ini()->endGroup();

        changed = true;
    }

    // Ini Options
    if (conf.iniEdited()) {
        writeConfIniOptions(iniOpt);

        changed = true;
    }

    if (changed) {
        iniFlush();
    }
}

void FortSettings::writeConfIniOptions(IniOptions &ini)
{
    // Save changed keys
    ini.save();

    // Password
    const bool isPasswordSet = (ini.hasPasswordSet() && ini.hasPassword() != hasPassword());
    if (isPasswordSet || !ini.password().isEmpty()) {
        setPassword(ini.password());
    }

    // Check Password on Uninstall
    if (ini.checkPasswordOnUninstallSet() || ini.hasPasswordSet()) {
        StartupUtil::setRegistryPasswordHash(
                ini.checkPasswordOnUninstall() ? passwordHash() : QString());

        saveIniValue(passwordHashKey(), passwordHash());
    }
}

void FortSettings::migrateIniOnLoad()
{
    if (!iniExists()) {
        iniFlush();
        return;
    }

    int version;
    if (checkIniVersion(version))
        return;

    // COMPAT: v3.4.0
    migrateExplorerIntegration(version);

    // COMPAT: v3.8.1
    if (version < 0x030801) {
        setCacheValue("confFlags/bootFilter", ini()->value("confFlags/provBoot"));
    }

    // COMPAT: v3.8.4
    if (version < 0x030804) {
        setCacheValue("confFlags/askToConnect", false);
    }

    // COMPAT: v3.9.10
    if (version < 0x030910) {
        setCacheValue("confFlags/blockTraffic", ini()->value("confFlags/stopTraffic"));
        setCacheValue("confFlags/blockInetTraffic", ini()->value("confFlags/stopInetTraffic"));
        setCacheValue("quota/blockInetTraffic", ini()->value("quota/stopInetTraffic"));
    }

    // COMPAT: v3.16.0
    if (version < 0x031600) {
        setCacheValue("confFlags/logApp", ini()->value("confFlags/logBlocked"));
        setCacheValue("confFlags/logBlockedConn", ini()->value("confFlags/logBlockedIp"));
        setCacheValue("confFlags/logAlertedConn", ini()->value("confFlags/logAlertedBlockedIp"));
    }

    // COMPAT: Not a new conf
    const QVariantMap values = oldConfValues(version);
    for (const auto &[key, value] : QtCompat::keyValueRange(values)) {
        setCacheValue(key, value);
    }

    // COMPAT: Keep the values for the conf DB's migration
    keepConfDbMigrationValues(version);
}

void FortSettings::migrateExplorerIntegration(int version)
{
    if (version >= 0x030400)
        return;

    // Windows Explorer integration: Args changed
    if (StartupUtil::isExplorerIntegrated()) {
        StartupUtil::setExplorerIntegrated(false);
        StartupUtil::setExplorerIntegrated(true);
    }
}

void FortSettings::keepConfDbMigrationValues(int version)
{
    // COMPAT: v3.20.0: Keep the App. Groups' enabled bits
    if (version < 0x032000) {
        setCacheValue("confFlags/appGroupBits", ini()->value("confFlags/appGroupBits"));
    }

    // COMPAT: v3.20.3: Keep the Statistics' active period
    if (version < 0x032003) {
        setCacheValue("stat/activePeriodFrom", ini()->value("stat/activePeriodFrom"));
        setCacheValue("stat/activePeriodTo", ini()->value("stat/activePeriodTo"));
    }
}

void FortSettings::migrateIniOnWrite()
{
    int version;
    if (checkIniVersionOnWrite(version))
        return;

    Settings::migrateIniOnWrite();

    // COMPAT: v3.4.0: .ini ~> .user.ini
    if (version < 0x030400) {
        removeIniKey("base/language");
        removeIniKey("hotKey");
        removeIniKey("stat/trafUnit");
        removeIniKey("graphWindow/visible");
        removeIniKey("graphWindow/geometry");
        removeIniKey("graphWindow/maximized");
        removeIniKey("optWindow");
        removeIniKey("progWindow");
        removeIniKey("zoneWindow");
        removeIniKey("connWindow");
    }

    // COMPAT: v3.8.1
    if (version < 0x030801) {
        removeIniKey("confFlags/provBoot");
        ini()->setValue("confFlags/bootFilter", cacheValue("confFlags/bootFilter"));
    }

    // COMPAT: v3.9.10
    if (version < 0x030910) {
        removeIniKey("confFlags/stopTraffic");
        removeIniKey("confFlags/stopInetTraffic");
        removeIniKey("quota/stopInetTraffic");
        ini()->setValue("confFlags/blockTraffic", cacheValue("confFlags/blockTraffic"));
        ini()->setValue("confFlags/blockInetTraffic", cacheValue("confFlags/blockInetTraffic"));
        ini()->setValue("quota/blockInetTraffic", cacheValue("quota/blockInetTraffic"));
    }

    // COMPAT: v3.14.9: .ini ~> .user.ini
    if (version < 0x031409) {
        removeIniKey("graphWindow");
    }

    // COMPAT: v3.16.0
    if (version < 0x031600) {
        removeIniKey("confFlags/logBlocked");
        removeIniKey("confFlags/logAllowedIp");
        removeIniKey("confFlags/logBlockedIp");
        removeIniKey("confFlags/logAlertedBlockedIp");
        ini()->setValue("confFlags/logApp", cacheValue("confFlags/logApp"));
        ini()->setValue("confFlags/logBlockedConn", cacheValue("confFlags/logBlockedConn"));
        ini()->setValue("confFlags/logAlertedConn", cacheValue("confFlags/logAlertedConn"));
    }

    // COMPAT: Not a new conf
    const QVariantMap values = oldConfValues(version);
    for (const auto &[key, value] : QtCompat::keyValueRange(values)) {
        ini()->setValue(key, value);
    }

    // COMPAT: Remove the values of the conf DB's migration
    removeConfDbMigrationKeys(version);
}

void FortSettings::removeConfDbMigrationKeys(int version)
{
    // COMPAT: v3.20.0
    if (version < 0x032000) {
        removeIniKey("confFlags/appGroupBits");
    }

    // COMPAT: v3.20.3
    if (version < 0x032003) {
        removeIniKey("stat/activePeriodFrom");
        removeIniKey("stat/activePeriodTo");
    }
}

QStringList FortSettings::unlockTypeStrings()
{
    return { tr("Window closed"), tr("Session lockout"), tr("Program exit"), tr("5 minutes"),
        tr("10 minutes"), tr("30 minutes"), tr("1 hour") };
}

int FortSettings::unlockTypeMinutes(UnlockType unlockType)
{
    if (unlockType < Unlock5Minutes)
        return 0;

    return unlockMinutesList[unlockType - Unlock5Minutes];
}
