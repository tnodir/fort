#include "confdata.h"

#include <conf/firewallconf.h>
#include <conf/proxy.h>
#include <qtcompat.h>
#include <util/net/actionrange.h>
#include <util/net/arearange.h>
#include <util/net/countryrange.h>
#include <util/net/dirrange.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/ipverrange.h>
#include <util/net/optionrange.h>
#include <util/net/pathrange.h>
#include <util/net/portrange.h>
#include <util/net/profilerange.h>
#include <util/net/protorange.h>
#include <util/net/zonesrange.h>

ConfData::ConfData(void *data) : m_data((char *) data), m_base((char *) data) { }

void ConfData::writeConf(const WriteConfArgs &wca, AppParseOptions &opt)
{
    PFORT_CONF_IO drvConfIo = PFORT_CONF_IO(m_data);
    PFORT_CONF drvConf = &drvConfIo->conf;

    drvConfIo->periods.active_mask = wca.state.activePeriodsMask;

    quint32 addrGroupsOff, dnsHttp3AddrsOff;
    quint32 wildAppsOff, prefixAppsOff, publisherAppsOff, exeAppsOff;

    m_data = drvConf->data;
    resetBase();

    addrGroupsOff = dataOffset();
    writeLongs(wca.ad.addressGroupOffsets);
    writeAddressRanges(wca.ad.addressRanges);

    dnsHttp3AddrsOff = dataOffset();
    writeAddressList(wca.dnsHttp3Range);

    wildAppsOff = dataOffset();
    writeApps(opt.wildAppsMap);

    prefixAppsOff = dataOffset();
    writeApps(opt.prefixAppsMap, /*useHeader=*/true);

    publisherAppsOff = dataOffset();
    writePublisherApps(opt.publisherAppsMap);

    exeAppsOff = dataOffset();
    writeApps(opt.exeAppsMap);

    ConfData(&drvConf->flags).writeConfFlags(wca.conf, wca.state);

    drvConf->proc_wild = opt.procWild;
    drvConf->proxy_apps = opt.proxyApps;
    drvConf->bind_apps = opt.bindApps;
    drvConf->file_checks = opt.fileChecks;

    drvConf->wild_apps_n = quint16(opt.wildAppsMap.size());
    drvConf->prefix_apps_n = quint16(opt.prefixAppsMap.size());
    drvConf->publisher_apps_n = quint16(opt.publisherAppsMap.size());
    drvConf->exe_apps_n = quint16(opt.exeAppsMap.size());

    drvConf->addr_groups_off = addrGroupsOff;
    drvConf->dns_http3_addrs_off = dnsHttp3AddrsOff;

    drvConf->wild_apps_off = wildAppsOff;
    drvConf->prefix_apps_off = prefixAppsOff;
    drvConf->publisher_apps_off = publisherAppsOff;
    drvConf->exe_apps_off = exeAppsOff;

    drvConf->proxies = wca.state.proxies;
    drvConf->proxies.unknown_app_proxy_id = wca.conf.defaultProxy().unsetProxyId();
    drvConf->binds = wca.state.binds;
}

void ConfData::writeConfFlags(const FirewallConf &conf, const ConfDriverState &state)
{
    PFORT_CONF_FLAGS confFlags = PFORT_CONF_FLAGS(m_data);

    confFlags->boot_filter = conf.bootFilter();
    confFlags->stealth_mode = conf.stealthMode();
    confFlags->trace_events = conf.traceEvents();

    confFlags->filter_enabled = conf.filterEnabled();
    confFlags->filter_locals = conf.filterLocals();
    confFlags->filter_local_net = conf.filterLocalNet();

    confFlags->block_traffic = conf.blockTraffic();
    confFlags->block_lan_traffic = conf.blockLanTraffic();
    confFlags->block_inet_traffic = conf.blockInetTraffic();
    confFlags->block_dns_ports = conf.blockDnsPorts();
    confFlags->allow_all_new = conf.allowAllNew();
    confFlags->ask_to_connect = conf.askToConnect();
    confFlags->group_blocked = conf.groupBlocked();
    confFlags->speed_limiter_enabled = conf.speedLimiterEnabled();
    confFlags->dns_forwarder_enabled = conf.dnsForwarderEnabled() && state.isService;
    confFlags->proxy_enabled = Proxy::isSupported() && conf.proxyEnabled();

    confFlags->app_block_all = conf.appBlockAll();
    confFlags->app_allow_all = conf.appAllowAll();

    confFlags->filter_mode = quint8(conf.filterMode());

    confFlags->log_stat = true; // always enabled for driver
    confFlags->log_stat_no_filter = conf.logStatNoFilter();
    confFlags->log_stat_reinjected = conf.logStatReinjected();
    confFlags->log_app = conf.logApp();

    confFlags->log_allowed_conn = conf.logAllowedConn();
    confFlags->log_blocked_conn = conf.logBlockedConn();
    confFlags->log_alerted_conn = conf.logAlertedConn();
    confFlags->log_dns_queries = conf.logDnsQueries();
}

void ConfData::writeAddressRanges(const addrranges_arr_t &addressRanges)
{
    for (const AddressRange &addressRange : addressRanges) {
        writeAddressRange(addressRange);
    }
}

void ConfData::writeAddressRange(const AddressRange &addressRange)
{
    PFORT_CONF_ADDR_GROUP addrGroup = PFORT_CONF_ADDR_GROUP(m_data);

    addrGroup->include_all = addressRange.includeAll();
    addrGroup->exclude_all = addressRange.excludeAll();

    addrGroup->include_zones = addressRange.includeZones();
    addrGroup->exclude_zones = addressRange.excludeZones();

    addrGroup->include_is_empty = addressRange.includeRange().isEmpty();
    addrGroup->exclude_is_empty = addressRange.excludeRange().isEmpty();

    m_data += FORT_CONF_ADDR_GROUP_OFF;

    writeAddressList(addressRange.includeRange());

    addrGroup->exclude_off = m_data - addrGroup->data;

    writeAddressList(addressRange.excludeRange());
}

void ConfData::writeAddressList(const IpRange &ipRange)
{
    writeIpRange(ipRange);
    writeIpRange(ipRange, /*isIPv6=*/true);
}

void ConfData::writeIpRange(const IpRange &ipRange, bool isIPv6)
{
    PFORT_CONF_ADDR_LIST addrList = PFORT_CONF_ADDR_LIST(m_data);

    addrList->ip_n = quint32(isIPv6 ? ipRange.ip6Size() : ipRange.ip4Size());
    addrList->pair_n = quint32(isIPv6 ? ipRange.pair6Size() : ipRange.pair4Size());

    m_data += FORT_CONF_ADDR_LIST_OFF;

    if (isIPv6) {
        writeIp6Array(ipRange.ip6Array());
        writeIp6Array(ipRange.pair6FromArray());
        writeIp6Array(ipRange.pair6ToArray());
    } else {
        writeLongs(ipRange.ip4Array());
        writeLongs(ipRange.pair4FromArray());
        writeLongs(ipRange.pair4ToArray());
    }
}

void ConfData::writePortRange(const PortRange &portRange)
{
    PFORT_CONF_PORT_LIST portList = PFORT_CONF_PORT_LIST(m_data);

    portList->port_n = quint8(portRange.portSize());
    portList->pair_n = quint8(portRange.pairSize());

    m_data += FORT_CONF_PORT_LIST_OFF;

    writeShorts(portRange.portArray());
    writeShorts(portRange.pairFromArray());
    writeShorts(portRange.pairToArray());
}

void ConfData::writeProtoRange(const ProtoRange &protoRange)
{
    PFORT_CONF_PROTO_LIST protoList = PFORT_CONF_PROTO_LIST(m_data);

    protoList->proto_n = quint8(protoRange.protoSize());
    protoList->pair_n = quint8(protoRange.pairSize());

    m_data += FORT_CONF_PROTO_LIST_OFF;

    writeBytes(protoRange.protoArray());
    writeBytes(protoRange.pairFromArray());
    writeBytes(protoRange.pairToArray());
}

void ConfData::writeIpVerRange(const IpVerRange &ipVerRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = (ipVerRange.isV4() ? FORT_RULE_FILTER_IP_VERSION_4 : 0)
            | (ipVerRange.isV6() ? FORT_RULE_FILTER_IP_VERSION_6 : 0);

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeDirRange(const DirRange &dirRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = (dirRange.isIn() ? FORT_RULE_FILTER_DIRECTION_IN : 0)
            | (dirRange.isOut() ? FORT_RULE_FILTER_DIRECTION_OUT : 0);

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeZonesRange(const ZonesRange &zonesRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = (zonesRange.isAccepted() ? FORT_RULE_FILTER_ZONES_ACCEPTED : 0)
            | (zonesRange.isRejected() ? FORT_RULE_FILTER_ZONES_REJECTED : 0);

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeAreaRange(const AreaRange &areaRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = (areaRange.isLocalhost() ? FORT_RULE_FILTER_AREA_LOCALHOST : 0)
            | (areaRange.isLan() ? FORT_RULE_FILTER_AREA_LAN : 0)
            | (areaRange.isInet() ? FORT_RULE_FILTER_AREA_INET : 0);

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeProfileRange(const ProfileRange &profileRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = profileRange.profileId();

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeActionRange(const ActionRange &actionRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = actionRange.actionTypeId();

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeOptionRange(const OptionRange &optionRange)
{
    PFORT_CONF_RULE_FILTER_FLAGS filter = PFORT_CONF_RULE_FILTER_FLAGS(m_data);

    filter->flags = optionRange.optionTypeIds();

    m_data += sizeof(FORT_CONF_RULE_FILTER_FLAGS);
}

void ConfData::writeHostRange(const HostRange &hostRange)
{
    const longlongs_arr_t nameIds = hostRange.nameIds();

    PFORT_CONF_RULE_FILTER_HOST filter = PFORT_CONF_RULE_FILTER_HOST(m_data);

    filter->name_n = quint32(nameIds.size());

    m_data += FORT_CONF_RULE_FILTER_HOST_OFF;

    writeLongLongs(nameIds);
}

void ConfData::writeCountryRange(const CountryRange &countryRange)
{
    const shorts_arr_t &codes = countryRange.codes();

    PFORT_CONF_RULE_FILTER_COUNTRY filter = PFORT_CONF_RULE_FILTER_COUNTRY(m_data);

    filter->country_n = quint16(codes.size());

    m_data += FORT_CONF_RULE_FILTER_COUNTRY_OFF;

    writeShorts(codes);
}

void ConfData::writePathRange(const PathRange &pathRange)
{
    const auto &entries = pathRange.entries();

    PFORT_CONF_RULE_FILTER_PATH filter = PFORT_CONF_RULE_FILTER_PATH(m_data);

    filter->path_n = quint16(entries.size());

    m_data += FORT_CONF_RULE_FILTER_PATH_OFF;

    for (const auto &entry : entries) {
        PFORT_CONF_RULE_FILTER_PATH_ENTRY confEntry = PFORT_CONF_RULE_FILTER_PATH_ENTRY(m_data);

        confEntry->len = quint16(entry.path.size());
        confEntry->type = entry.type;

        m_data += FORT_CONF_RULE_FILTER_PATH_ENTRY_OFF;

        writeString(entry.path);
    }
}

void ConfData::writeApps(const appdata_map_t &appsMap, bool useHeader)
{
    quint32 *offp = (quint32 *) m_data;
    const quint32 offTableSize = quint32(useHeader ? FORT_CONF_STR_HEADER_SIZE(appsMap.size()) : 0);
    char *p = m_data + offTableSize;
    quint32 off = 0;

    if (useHeader) {
        *offp++ = 0;
    }

    for (const auto &[kernelPath, appEntryData] : QtCompat::keyValueRange(appsMap)) {
        off += writeAppEntry(p + off, kernelPath, appEntryData);

        if (useHeader) {
            *offp++ = off;
        }
    }

    m_data += offTableSize + FORT_CONF_STR_DATA_SIZE(off);
}

void ConfData::writePublisherApps(const publisher_appdata_map_t &appsMap)
{
    quint32 off = 0;

    for (const auto &[appKey, appEntryData] : QtCompat::keyValueRange(appsMap)) {
        off += writeAppEntry(m_data + off, appKey.path, appEntryData);
    }

    m_data += FORT_CONF_STR_DATA_SIZE(off);
}

quint32 ConfData::writeAppEntry(
        char *p, const QString &kernelPath, const AppEntryData &appEntryData)
{
    const int kernelPathSize = kernelPath.size();
    const QByteArray &ruleData = appEntryData.ruleData;
    const quint32 ruleSize = quint32(ruleData.size());

    const quint16 appPathLen = quint16(kernelPathSize * sizeof(wchar_t));

    PFORT_APP_ENTRY entry = PFORT_APP_ENTRY(p);
    entry->app_data = appEntryData.appData;
    entry->rule_size = ruleSize;
    entry->path_len = appPathLen;

    kernelPath.toWCharArray(entry->path);
    entry->path[kernelPathSize] = L'\0';

    memcpy(p + FORT_CONF_APP_ENTRY_RULE_OFF(appPathLen), ruleData.constData(), ruleSize);

    return FORT_CONF_APP_ENTRY_SIZE(appPathLen, ruleSize);
}

quint32 ConfData::migrateZoneDataSize(const QByteArray &zoneData)
{
    PCFORT_CONF_ADDR_LIST addr_list = PCFORT_CONF_ADDR_LIST(zoneData.data());

    // Old zone's data contains only the IPv4 list
    if (FORT_CONF_ADDR4_LIST_SIZE(addr_list->ip_n, addr_list->pair_n) == zoneData.size())
        return FORT_CONF_ADDR6_LIST_SIZE(0, 0);

    return 0;
}

void ConfData::migrateZoneData(const QByteArray &zoneData)
{
    if (migrateZoneDataSize(zoneData) != 0) {
        IpRange ipRange;
        writeIpRange(ipRange, /*isIPv6=*/true);
    }
}

void ConfData::writeBytes(const bytes_arr_t &array)
{
    writeData(array.constData(), array.size(), sizeof(quint8));
}

void ConfData::writeShorts(const shorts_arr_t &array)
{
    writeData(array.constData(), array.size(), sizeof(quint16));
}

void ConfData::writeLongs(const longs_arr_t &array)
{
    writeData(array.constData(), array.size(), sizeof(quint32));
}

void ConfData::writeLongLongs(const longlongs_arr_t &array)
{
    writeData(array.constData(), array.size(), sizeof(quint64));
}

void ConfData::writeIp6Array(const ip6_arr_t &array)
{
    writeData(array.constData(), array.size(), sizeof(ip6_addr_t));
}

void ConfData::writeData(void const *src, int elemCount, uint elemSize)
{
    const size_t arraySize = size_t(elemCount) * elemSize;

    memcpy(m_data, src, arraySize);

    m_data += arraySize;
}

void ConfData::writeChars(const chars_arr_t &array)
{
    const size_t arraySize = size_t(array.size());

    memcpy(m_data, array.constData(), arraySize);

    m_data += FORT_CONF_STR_DATA_SIZE(arraySize);
}

void ConfData::writeArray(const QByteArray &array)
{
    const size_t arraySize = size_t(array.size());

    memcpy(m_data, array.constData(), arraySize);

    m_data += arraySize;
}

void ConfData::writeString(const QString &s)
{
    wchar_t *array = (wchar_t *) m_data;

    const int n = s.toWCharArray(array);

    array[n] = L'\0';

    m_data += (n + 1) * sizeof(wchar_t); // +1 for the null terminator
}
