#include "filtersimulator.h"

#include <algorithm>
#include <optional>

#include <common/fortcountry.h>

#include <appinfo/appfilemanager.h>
#include <appinfo/appinfomanager.h>
#include <appinfo/appinfoutil.h>
#include <dns/dnsmanager.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/envmanager.h>
#include <task/taskinfozonedownloader.h>
#include <task/taskmanager.h>
#include <util/bitutil.h>
#include <util/fileutil.h>

#include "confappmanager.h"
#include "confgroupmanager.h"
#include "confmanager.h"
#include "confpublishermanager.h"
#include "confrulemanager.h"

using namespace Fort;

namespace {

bool subRuleIdsEqual(const FORT_CONF_META_CONN &conn, const FORT_CONF_META_CONN &other)
{
    const UINT16 *subRuleIds = conn.sub_rule_ids;

    return conn.sub_rule_ids_count == other.sub_rule_ids_count
            && std::equal(subRuleIds, subRuleIds + conn.sub_rule_ids_count, other.sub_rule_ids);
}

bool connDecisionChanged(const FORT_CONF_META_CONN &conn, const FORT_CONF_META_CONN &other)
{
    if (conn.reason != other.reason || conn.rule_id != other.rule_id)
        return true;

    if (!subRuleIdsEqual(conn, other))
        return true;

    return conn.act.zone_id != other.act.zone_id || conn.act.terminated != other.act.terminated;
}

// The path's file info as the Service read it: its check takes seconds for a big file; false while
// it isn't checked, e.g. looked up by the UI without the signature
bool loadPathFileInfo(const QString &appPath, AppInfo &appInfo)
{
    if (appInfoManager()->loadFreshInfoFromDb(appPath, appInfo)) {
        if (!appInfo.isSignOutdated())
            return true;

        appInfoManager()->lookupAppInfoUrgent(appPath);

        // A failed signature's check is outdated at once: answered by it
        return appInfo.signStatus == AppInfo::SignError;
    }

    // The Service can't read a file it doesn't see: a missing one or of a user's network drive
    if (!AppInfoUtil::fileExists(appPath)) {
        appInfo = {};
        appInfo.signStatus = AppInfo::SignError;
        return true;
    }

    appInfoManager()->lookupAppInfoUrgent(appPath);

    // The info of a file which can't be read isn't fresh
    return appInfo.isFileReadFailed();
}

// The path's file as the Service checked it for the path's Program, by its cached info; nullopt
// while it isn't checked
std::optional<FORT_APP_FILE> pathFileAnswer(const QString &appPath, quint32 appId, bool inherited)
{
    AppInfo appInfo;
    if (!loadPathFileInfo(appPath, appInfo))
        return std::nullopt;

    auto appFileManager = Fort::appFileManager();

    const App app = appFileManager->checkedApp(appId, appPath, inherited);

    return appInfo.isFileReadFailed()
            ? AppFileManager::unreadFileAnswer(app)
            : appFileManager->fileAnswer(appInfo.fileSnapshot(), appPath, app);
}

// The path of the inherited Program, else of the process
const QString &simAppPath(const FilterSimConn &simConn)
{
    return simConn.inheritAppPath.isEmpty() ? simConn.appPath : simConn.inheritAppPath;
}

// The Program by the path, then by the process's file as the driver checks it
FORT_CONF_APP_FIND_RESULT findSimApp(const char *drvConf, FilterSimConn &simConn)
{
    const bool inherited = !simConn.inheritAppPath.isEmpty();
    const QString &appPath = simAppPath(simConn);

    FORT_CONF_APP_FIND_RESULT app = DriverCommon::confAppFind(drvConf, appPath);

    // The Service checks the files itself
    if (simConn.conn.is_fort_service
            || !DriverCommon::confAppFileNeeded(drvConf, app.data, inherited))
        return app;

    simConn.fileChecked = true;
    FilterSimulator::fillConnFile(simConn, app.data.app_id);

    // The driver waits for the file's check by the path's Program
    if (simConn.conn.file_unknown)
        return app;

    const FORT_CONF_APP_FIND_RESULT fileApp =
            DriverCommon::confAppFileFind(drvConf, appPath, app, simConn.file);

    if (!fileApp.data.flags.found) {
        simConn.rejectedAppId = app.data.flags.found
                ? app.data.app_id
                : quint32(confPublisherManager()->publisherMaskAppIds(appPath).value(0));
    }

    return fileApp;
}

// The DNS Forwarder while it receives the system's queries, whose answers add their addresses to
// the driver; else null
DnsManager *receivingDnsManager()
{
    auto dnsManager = Fort::dnsManager();
    if (dnsManager == nullptr || !dnsManager->status().isReceiving())
        return nullptr;

    return dnsManager;
}

// The DNS Forwarder's match of the host name, as of an answer with addresses
FilterSimConn::HostNameResult matchSimHostName(
        const QString &hostName, HostMatch &match, quint8 &blockZoneId)
{
    auto dnsManager = receivingDnsManager();
    if (dnsManager == nullptr)
        return FilterSimConn::HostNameNoForwarder;

    const quint32 blockZonesMask = dnsManager->matchName(hostName, /*matchRefs=*/true, match);
    if (blockZonesMask != 0) {
        blockZoneId = BitUtil::bitScanForward(blockZonesMask) + 1;
        return FilterSimConn::HostNameBlocked;
    }

    return FilterSimConn::HostNameMatched;
}

// The remote IP is of the host name's addresses, which the DNS Forwarder adds to the driver
void simulateConnHostName(DriverCommon::ConnFilterConf cf, FilterSimConn &simConn,
        const FORT_CONF_APP_FIND_RESULT &app)
{
    HostMatch match;
    quint8 blockZoneId = 0;

    simConn.hostNameResult = matchSimHostName(simConn.hostName, match, blockZoneId);

    FORT_CONF_META_CONN &conn = simConn.conn;

    if (simConn.hostNameResult == FilterSimConn::HostNameBlocked) {
        // The name isn't resolved: the program doesn't connect
        simConn.result = DriverCommon::ConnFilterBlocked;
        conn.app = app;
        conn.act.zone_id = blockZoneId;
        return;
    }

    conn.host_zones_mask = match.zonesMask;

    cf.hostNameIds = &match.nameIds;

    simConn.result = DriverCommon::confConnFilter(cf, &conn, app);
}

// The driver redirects the App's connection to its proxy's relay: it's filtered as proxied.
// The logged proxied one is of the App's current proxy too.
void simulateConnRedirect(const DriverCommon::ConnFilterConf &cf, FilterSimConn &simConn,
        const FORT_CONF_APP_FIND_RESULT &app)
{
    FORT_CONF_META_CONN &conn = simConn.conn;

    if (conn.proxied || DriverCommon::confConnRedirected(cf, &conn, app.data)) {
        conn.proxied = true;
        conn.proxy_id = app.data.proxy_id;
    }
}

// The remote IP's names aren't known
void simulateConnUnknownHost(const DriverCommon::ConnFilterConf &cf, FilterSimConn &simConn,
        const FORT_CONF_APP_FIND_RESULT &app, const HostMatch &allHostMatch)
{
    simConn.result = DriverCommon::confConnFilter(cf, &simConn.conn, app);

    simConn.hostDependent = FilterSimulator::isConnHostDependent(cf, simConn, app, allHostMatch);
}

}

bool FilterSimulator::writeConf()
{
    auto confManager = Fort::confManager();

    if (!m_confBuf.writeConf(confManager->conf(), confAppManager(), envManager(),
                confManager->driverConfState())) {
        m_errorMessage = "Conf error: " + m_confBuf.errorMessage();
        return false;
    }

    readCountryTable();

    const auto zones = taskManager()->taskInfoZoneDownloader()->loadZonesData();

    m_zonesBuf.writeZones(zones.dataZonesMask, zones.enabledMask, zones.dataSize, zones.zonesData);

    if (receivingDnsManager() != nullptr) {
        m_allHostMatch = { .zonesMask = zones.hostsMask,
            .nameIds = confManager->hostRefs().nameIds() };
    }

    if (!writeRules())
        return false;

    m_groupsBuf.writeGroups(*confGroupManager(), confGroupManager()->activeGroupsMask());

    return true;
}

void FilterSimulator::readCountryTable()
{
    m_countryTable = FileUtil::readFileData(settings()->countryTableFilePath());
    if (m_countryTable.isEmpty())
        return;

    const auto table = PCFORT_COUNTRY_TABLE(m_countryTable.constData());

    if (!fort_country_table_valid(table, quint32(m_countryTable.size()))) {
        m_countryTable.clear(); // the driver doesn't load it
    }
}

bool FilterSimulator::writeRules()
{
    if (!m_rulesBuf.writeRules(*confRuleManager())) {
        m_errorMessage = "Rules error: " + m_rulesBuf.errorMessage();
        return false;
    }

    return true;
}

void FilterSimulator::simulate(FilterSimConn &simConn) const
{
    const char *drvConf = m_confBuf.data() + DriverCommon::confIoConfOff();

    const DriverCommon::ConnPaths paths(simConn.conn, simAppPath(simConn), simConn.appPath);
    const DriverCommon::ConnFilterConf cf = connFilterConf();

    simConn.conn.country = connCountry(simConn.conn);
    simConn.conn.process_id = FileUtil::isSystemApp(simConn.appPath) ? FORT_SYSTEM_PROCESS_ID : 0;

    const FORT_CONF_APP_FIND_RESULT app = findSimApp(drvConf, simConn);

    simulateConn(cf, simConn, app, m_allHostMatch);

    simConn.conn.app.rule = nullptr; // points into the conf buffer
}

void FilterSimulator::fillConnFile(FilterSimConn &simConn, quint32 appId)
{
    FORT_APP_FILE &file = simConn.file;

    // The unverified file's publisher and change are unknown
    if (simConn.fileUnverified.value_or(false)) {
        file = { .unverified = true };
        return;
    }

    // The driver doesn't check the System's file
    const bool fileRead = (!simConn.fileChanged || !simConn.publisherId)
            && simConn.conn.process_id != FORT_SYSTEM_PROCESS_ID;
    if (fileRead) {
        const std::optional<FORT_APP_FILE> answer =
                pathFileAnswer(simConn.appPath, appId, !simConn.inheritAppPath.isEmpty());
        if (!answer) {
            simConn.conn.file_unknown = true;
            return;
        }

        file = *answer;
    }

    file.changed = simConn.fileChanged.value_or(bool(file.changed));
    file.untrusted = Publisher::isExcludedFile(simConn.appPath);
    file.publisher_id = simConn.publisherId.value_or(file.publisher_id);
    file.unverified = simConn.fileUnverified.value_or(bool(file.unverified));
}

void FilterSimulator::simulateConn(const DriverCommon::ConnFilterConf &cf, FilterSimConn &simConn,
        const FORT_CONF_APP_FIND_RESULT &app, const HostMatch &allHostMatch)
{
    simConn.conn.flow_ip6 = simConn.conn.isIPv6; // the socket's kind isn't known

    simulateConnRedirect(cf, simConn, app);
    DriverCommon::confConnBind(cf, &simConn.conn, app.data);

    if (!simConn.hostName.isEmpty()) {
        simulateConnHostName(cf, simConn, app);
    } else {
        simulateConnUnknownHost(cf, simConn, app, allHostMatch);
    }
}

bool FilterSimulator::isConnHostDependent(DriverCommon::ConnFilterConf cf,
        const FilterSimConn &simConn, const FORT_CONF_APP_FIND_RESULT &app,
        const HostMatch &allHostMatch)
{
    if (allHostMatch.isEmpty())
        return false;

    FORT_CONF_META_CONN conn = simConn.conn;
    conn.host_zones_mask = allHostMatch.zonesMask;

    cf.hostNameIds = &allHostMatch.nameIds;

    const DriverCommon::ConnFilterResult result = DriverCommon::confConnFilter(cf, &conn, app);

    return result != simConn.result || connDecisionChanged(conn, simConn.conn);
}

quint16 FilterSimulator::connCountry(const FORT_CONF_META_CONN &conn) const
{
    if (m_countryTable.isEmpty())
        return 0;

    const auto table = PCFORT_COUNTRY_TABLE(m_countryTable.constData());

    return fort_country_find(table, &conn.remote_ip, conn.isIPv6);
}

DriverCommon::ConnFilterConf FilterSimulator::connFilterConf() const
{
    return {
        .drvConfIo = m_confBuf.data(),
        .drvZones = m_zonesBuf.dataOrNull(),
        .drvRules = m_rulesBuf.dataOrNull(),
        .drvGroups = m_groupsBuf.dataOrNull(),
    };
}
