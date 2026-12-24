#include "usersettings.h"

#include <fort_version.h>

#include <fortglobal.h>
#include <fortsettings.h>

UserSettings::UserSettings(QObject *parent) : Settings(parent), m_iniUser(this) { }

void UserSettings::setUp()
{
    auto settings = Fort::settings();

    iniUser().setDefaultLanguage(settings->defaultLanguage());

    setupIni(settings->userPath() + APP_BASE + ".user.ini");
}

void UserSettings::migrateQtVerOnLoad()
{
    if (checkQtVersionIsValid())
        return;

    const QVariant emptyArray = QByteArray();

    setCacheValue("progWindow/appsHeader", emptyArray);
    setCacheValue("ruleWindow/rulesHeader", emptyArray);
    setCacheValue("serviceWindow/servicesHeader", emptyArray);
    setCacheValue("zoneWindow/zonesHeader", emptyArray);
    setCacheValue("connWindow/connListHeader", emptyArray);
    setCacheValue("connHistoryWindow/connsHeader", emptyArray);
    setCacheValue("connHistoryWindow/trafHeader", emptyArray);
    setCacheValue("activityWindow/header", emptyArray);
}

void UserSettings::migrateQtVerOnWrite()
{
    if (checkQtVersionIsEqual())
        return;

    Settings::migrateQtVerOnWrite();
}

void UserSettings::migrateIniOnLoad()
{
    if (!iniExists()) {
        iniUser().saveDefaultIni();
        return;
    }

    int version;
    if (checkIniVersion(version))
        return;

    Settings::migrateIniOnLoad();

    migrateUserIniOnLoad(version);

    // COMPAT: v3.9.11
    if (version < 0x030911) {
        setCacheValue("prog/notifyMessage", ini()->value("tray/alertMessage"));
    }

    // COMPAT: v3.20.1: Statistics window ~> Traffic & Connections windows
    if (version < 0x032001) {
        // The cached values of the "statWindow" keys may be migrated from older versions
        setCacheValue("connWindow/geometry", iniValue("statWindow/geometry"));
        setCacheValue("connWindow/maximized", iniValue("statWindow/maximized"));
        setCacheValue("connWindow/autoScroll", iniValue("statWindow/autoScroll"));
        setCacheValue("hotKey/traffic", iniValue("hotKey/statistics"));
    }

    // COMPAT: v3.21.1: My Fort window ~> Main window
    if (version < 0x032101) {
        setCacheValue("mainWindow/autoShowWindow", iniValue("homeWindow/autoShowWindow"));
        setCacheValue("hotKey/main", iniValue("hotKey/home"));
    }

    migrateGraphIniOnLoad(version);
}

void UserSettings::migrateIniOnWrite()
{
    int version;
    if (checkIniVersionOnWrite(version))
        return;

    Settings::migrateIniOnWrite();

    migrateUserIniOnWrite(version);

    // COMPAT: v3.6.2: Remove "Dark Mode"
    if (version < 0x030602) {
        removeIniKey("base/isDarkMode");
    }

    // COMPAT: v3.6.8: Rules tab ~> Policies window
    if (version < 0x030608) {
        removeIniKey("optWindow/rulesPresetSplit");
        removeIniKey("optWindow/rulesGlobalSplit");
        removeIniKey("optWindow/rulesSplit");
        removeIniKey("optWindow/rulesSplitVersion");
    }

    // COMPAT: v3.9.11
    if (version < 0x030911) {
        removeIniKey("tray/alertMessage");
    }

    // COMPAT: v3.13.6
    if (version < 0x031306) {
        removeIniKey("home/autoShowMenu");
    }

    // COMPAT: v3.20.1: Statistics window ~> Traffic & Connections windows
    if (version < 0x032001) {
        removeIniKey("statWindow/connListHeader");
        removeIniKey("statWindow/connListHeaderVersion");
        removeIniKey("statWindow/autoScroll");
        removeIniKey("statWindow/showHostNames");
        removeIniKey("statWindow/tabIndex");
        removeIniKey("hotKey/statistics");
        ini()->setValue("connWindow/geometry", cacheValue("connWindow/geometry"));
        ini()->setValue("connWindow/maximized", cacheValue("connWindow/maximized"));
        ini()->setValue("connWindow/autoScroll", cacheValue("connWindow/autoScroll"));
        ini()->setValue("hotKey/traffic", cacheValue("hotKey/traffic"));
    }

    // COMPAT: v3.21.1: My Fort window ~> Main window
    if (version < 0x032101) {
        removeIniKey("homeWindow");
        removeIniKey("hotKey/home");
        ini()->setValue("mainWindow/autoShowWindow", cacheValue("mainWindow/autoShowWindow"));
        ini()->setValue("hotKey/main", cacheValue("hotKey/main"));
    }

    migrateGraphIniOnWrite(version);
}

// COMPAT: v3.4.0: .ini ~> .user.ini
void UserSettings::migrateUserIniOnLoad(int version)
{
    if (version >= 0x030400)
        return;

    setCacheValue("statWindow/trafUnit", ini()->value("stat/trafUnit"));
    setCacheValue("statWindow/trafSplit", ini()->value("optWindow/statSplit"));
    setCacheValue("statWindow/geometry", ini()->value("connWindow/geometry"));
    setCacheValue("statWindow/connListHeader", ini()->value("connWindow/connListHeader"));
    setCacheValue(
            "statWindow/connListHeaderVersion", ini()->value("connWindow/connListHeaderVersion"));
    setCacheValue("statWindow/autoScroll", ini()->value("connWindow/autoScroll"));
    setCacheValue("statWindow/maximized", ini()->value("connWindow/maximized"));
}

// COMPAT: v3.4.0: .ini ~> .user.ini
void UserSettings::migrateUserIniOnWrite(int version)
{
    if (version >= 0x030400)
        return;

    removeIniKey("base/debug");
    removeIniKey("base/console");
    removeIniKey("base/passwordHash");
    removeIniKey("confFlags");
    removeIniKey("stat");
    removeIniKey("quota");
    removeIniKey("optWindow/statSplit");
    removeIniKey("connWindow");
    ini()->setValue("statWindow/geometry", cacheValue("statWindow/geometry"));
    ini()->setValue("statWindow/trafUnit", cacheValue("statWindow/trafUnit"));
    ini()->setValue("statWindow/trafSplit", cacheValue("statWindow/trafSplit"));
    ini()->setValue("statWindow/connListHeader", cacheValue("statWindow/connListHeader"));
    ini()->setValue(
            "statWindow/connListHeaderVersion", cacheValue("statWindow/connListHeaderVersion"));
    ini()->setValue("statWindow/autoScroll", cacheValue("statWindow/autoScroll"));
    ini()->setValue("statWindow/maximized", cacheValue("statWindow/maximized"));
}

// COMPAT: v3.21.2: Graph: "Hide Y axis scale labels" ~> "Y axis scale labels"
void UserSettings::migrateGraphIniOnLoad(int version)
{
    if (version >= 0x032102)
        return;

    const QVariant hideYAxisLabels = iniValue("graphWindow/hideYAxisLabels");
    if (!hideYAxisLabels.isNull()) {
        setCacheValue("graphWindow/yAxisLabels", !hideYAxisLabels.toBool());
    }
}

// COMPAT: v3.21.2: Graph: "Hide Y axis scale labels" ~> "Y axis scale labels"
void UserSettings::migrateGraphIniOnWrite(int version)
{
    if (version >= 0x032102)
        return;

    removeIniKey("graphWindow/hideYAxisLabels");

    const QVariant yAxisLabels = cacheValue("graphWindow/yAxisLabels");
    if (!yAxisLabels.isNull()) {
        ini()->setValue("graphWindow/yAxisLabels", yAxisLabels);
    }
}
