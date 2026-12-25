#ifndef INIOPTIONS_H
#define INIOPTIONS_H

#include <util/ini/mapsettings.h>

#define DEFAULT_FILTER_OFF_SECONDS     0 // Disabled
#define DEFAULT_AUTO_LEARN_SECONDS     60
#define DEFAULT_ASK_TO_CONNECT_SECONDS 30
#define DEFAULT_MONTH_START            1
#define DEFAULT_TRAF_HOUR_KEEP_DAYS    90 // ~3 months
#define DEFAULT_TRAF_DAY_KEEP_DAYS     365 // ~1 year
#define DEFAULT_TRAF_MONTH_KEEP_MONTHS 36 // ~3 years
#define DEFAULT_LOG_CONN_KEEP_COUNT    10000
#define DEFAULT_HIST_CONN_KEEP_DAYS    30
#define DEFAULT_HIST_CONN_KEEP_COUNT   1000000
#define DEFAULT_HIST_TRAF_KEEP_DAYS    365 // ~1 year
#define DEFAULT_COUNTRY_DB_URL                                                                     \
    "https://download.db-ip.com/free/dbip-country-lite-{YYYY}-{MM}.csv.gz"

class IniOptions : public MapSettings
{
public:
    enum FileChangeAskMode : qint8 {
        FileChangeAskNever = 0,
        FileChangeAskPublisher, // on the publisher's change
        FileChangeAskAny,
    };

    enum VirusTotalMode : qint8 {
        VirusTotalOff = 0,
        VirusTotalByButton,
        VirusTotalAutoAlert, // also at once for the program shown by the Alert Program window
    };

    explicit IniOptions(Settings *settings = nullptr);

    bool logDebug() const { return valueBool("base/debug"); }
    void setLogDebug(bool v) { setValue("base/debug", v); }

    bool logConsole() const { return valueBool("base/console"); }
    void setLogConsole(bool v) { setValue("base/console", v); }

    bool hasPasswordSet() const { return contains("base/hasPassword_"); }

    bool hasPassword() const { return valueBool("base/hasPassword_"); }
    void setHasPassword(bool v) { setValue("base/hasPassword_", v); }

    QString password() const { return valueText("base/password_"); }
    void setPassword(const QString &v) { setValue("base/password_", v); }

    int filterOffSeconds() const
    {
        return valueInt("conf/filterOffSeconds", DEFAULT_FILTER_OFF_SECONDS);
    }
    void setFilterOffSeconds(int v) { setValue("conf/filterOffSeconds", v); }

    // The Auto-Learn of a new conf, till the mode is left: only it has the default duration
    int initialAutoLearnSeconds() const
    {
        return valueInt("conf/initialAutoLearnSeconds", DEFAULT_AUTO_LEARN_SECONDS);
    }
    void setInitialAutoLearnSeconds(int v) { setValue("conf/initialAutoLearnSeconds", v); }
    void saveInitialAutoLearnSeconds(int v);

    // Read without a default: the first read's default would be cached
    int autoLearnSeconds() const
    {
        const QVariant seconds = value("conf/autoLearnSeconds");
        if (!seconds.isNull()) {
            return seconds.toInt();
        }
        return initialAutoLearnSeconds();
    }
    void setAutoLearnSeconds(int v) { setValue("conf/autoLearnSeconds", v); }

    // The Auto-Learn has the default duration, not the user's one
    bool isInitialAutoLearn() const
    {
        return value("conf/autoLearnSeconds").isNull() && initialAutoLearnSeconds() != 0;
    }

    // The Setup Wizard is shown on the start with a new conf, till it's closed
    bool setupWizardShown() const { return valueBool("conf/setupWizardShown"); }
    void setSetupWizardShown(bool v) { setValue("conf/setupWizardShown", v); }

    // Ask again on a Program's file change
    int fileChangeAskMode() const
    {
        return valueInt("conf/fileChangeAskMode", FileChangeAskPublisher);
    }
    void setFileChangeAskMode(int v) { setValue("conf/fileChangeAskMode", v); }

    bool taskInfoListSet() const { return contains("task/infoList_"); }

    QVariant taskInfoList() const { return value("task/infoList_"); }
    void setTaskInfoList(const QVariant &v) { setValue("task/infoList_", v); }

    bool noServiceControl() const { return valueBool("protect/noServiceControl"); }
    void setNoServiceControl(bool v) { setValue("protect/noServiceControl", v); }

    // Control::CmdLineMode
    int cmdLineMode() const;
    void setCmdLineMode(int v) { setValue("protect/cmdLineMode", v); }

    bool checkPasswordOnUninstallSet() const
    {
        return contains("protect/checkPasswordOnUninstall");
    }

    bool checkPasswordOnUninstall() const { return valueBool("protect/checkPasswordOnUninstall"); }
    void setCheckPasswordOnUninstall(bool v) { setValue("protect/checkPasswordOnUninstall", v); }

    static QString quotaDayAlertedKey() { return "quota/dayAlerted"; }
    static QString quotaMonthAlertedKey() { return "quota/monthAlerted"; }

    int quotaDayMb() const { return valueInt("quota/quotaDayMb"); }
    void setQuotaDayMb(int v) { setValue("quota/quotaDayMb", v); }

    int quotaMonthMb() const { return valueInt("quota/quotaMonthMb"); }
    void setQuotaMonthMb(int v) { setValue("quota/quotaMonthMb", v); }

    bool quotaBlockInetTraffic() const { return valueBool("quota/blockInetTraffic"); }
    void setQuotaBlockInternet(bool v) { setValue("quota/blockInetTraffic", v); }

    int monthStart() const { return valueInt("stat/monthStart", DEFAULT_MONTH_START); }
    void setMonthStart(int v) { setValue("stat/monthStart", v); }

    int trafHourKeepDays() const
    {
        return valueInt("stat/trafHourKeepDays", DEFAULT_TRAF_HOUR_KEEP_DAYS);
    }
    void setTrafHourKeepDays(int v) { setValue("stat/trafHourKeepDays", v); }

    int trafDayKeepDays() const
    {
        return valueInt("stat/trafDayKeepDays", DEFAULT_TRAF_DAY_KEEP_DAYS);
    }
    void setTrafDayKeepDays(int v) { setValue("stat/trafDayKeepDays", v); }

    int trafMonthKeepMonths() const
    {
        return valueInt("stat/trafMonthKeepMonths", DEFAULT_TRAF_MONTH_KEEP_MONTHS);
    }
    void setTrafMonthKeepMonths(int v) { setValue("stat/trafMonthKeepMonths", v); }

    bool connClearOnExit() const { return valueBool("stat/connClearOnExit", true); }
    void setConnClearOnExit(bool v) { setValue("stat/connClearOnExit", v, true); }

    int connKeepCount() const
    {
        return valueInt("stat/connKeepCount", DEFAULT_LOG_CONN_KEEP_COUNT);
    }
    void setConnKeepCount(int v) { setValue("stat/connKeepCount", v); }

    // The history of the allowed connections with their traffic
    bool histEnabled() const { return valueBool("stat/histEnabled"); }
    void setHistEnabled(bool v) { setValue("stat/histEnabled", v); }

    bool histLocalNet() const { return valueBool("stat/histLocalNet"); }
    void setHistLocalNet(bool v) { setValue("stat/histLocalNet", v); }

    int histConnKeepDays() const
    {
        return valueInt("stat/histConnKeepDays", DEFAULT_HIST_CONN_KEEP_DAYS);
    }
    void setHistConnKeepDays(int v) { setValue("stat/histConnKeepDays", v); }

    int histConnKeepCount() const
    {
        return valueInt("stat/histConnKeepCount", DEFAULT_HIST_CONN_KEEP_COUNT);
    }
    void setHistConnKeepCount(int v) { setValue("stat/histConnKeepCount", v); }

    // The hosts' traffic by hours
    int histTrafKeepDays() const
    {
        return valueInt("stat/histTrafKeepDays", DEFAULT_HIST_TRAF_KEEP_DAYS);
    }
    void setHistTrafKeepDays(int v) { setValue("stat/histTrafKeepDays", v); }

    bool updateKeepCurrentVersion() const { return valueBool("autoUpdate/keepCurrentVersion"); }
    void setUpdateKeepCurrentVersion(bool v) { setValue("autoUpdate/keepCurrentVersion", v); }

    bool updateAutoDownload() const { return valueBool("autoUpdate/autoDownload"); }
    void setUpdateAutoDownload(bool v) { setValue("autoUpdate/autoDownload", v); }

    bool updateAutoInstall() const { return valueBool("autoUpdate/autoInstall"); }
    void setUpdateAutoInstall(bool v) { setValue("autoUpdate/autoInstall", v); }

    bool progRemoveLearntApps() const { return valueBool("prog/removeLearntApps"); }
    void setProgRemoveLearntApps(bool v) { setValue("prog/removeLearntApps", v); }

    bool progPurgeOnMounted() const { return valueBool("prog/purgeOnMounted", true); }
    void setProgPurgeOnMounted(bool v) { setValue("prog/purgeOnMounted", v, true); }

    // The Hosts Zones, whose names aren't found
    quint32 dnsBlockZones() const { return valueUInt("dns/blockZones"); }
    void setDnsBlockZones(quint32 v) { setValue("dns/blockZones", v); }

    // The system's queries are sent to the forwarder by an NRPT rule, else by the adapters' DNS
    // servers set to it
    bool dnsRedirectByNrpt() const { return valueBool("dns/redirectByNrpt", true); }
    void setDnsRedirectByNrpt(bool v) { setValue("dns/redirectByNrpt", v, true); }

    // The single-label names are sent to the forwarder without an adapter's DNS suffix
    bool dnsAllowUnqualifiedQuery() const { return valueBool("dns/allowUnqualifiedQuery", true); }
    void setDnsAllowUnqualifiedQuery(bool v) { setValue("dns/allowUnqualifiedQuery", v, true); }

    // Empty for the adapters' DNS servers
    QStringList dnsServers() const { return valueList("dns/servers"); }
    void setDnsServers(const QStringList &v) { setValue("dns/servers", v); }

    // Check the programs' files by the API key
    int virusTotalMode() const { return valueInt("virusTotal/mode", VirusTotalOff); }
    void setVirusTotalMode(int v) { setValue("virusTotal/mode", v); }

    // Encrypted for the local machine: empty, when the .ini is of another one
    QString virusTotalApiKey() const;
    // Returns false, when it can't be encrypted: the key isn't changed
    bool setVirusTotalApiKey(const QString &v);

    // "{YYYY}" and "{MM}" are of the current month by UTC; a local file's path too
    QString countryDbUrl() const { return valueText("country/dbUrl", DEFAULT_COUNTRY_DB_URL); }
    void setCountryDbUrl(const QString &v) { setValue("country/dbUrl", v); }
};

#endif // INIOPTIONS_H
