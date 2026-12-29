#include "firewallconf.h"

#include <manager/envmanager.h>
#include <util/net/netutil.h>

#include "addressgroup.h"

namespace {

struct FlagGroupKey
{
    FirewallConf::FlagGroup group;
    const char *key;
};

// The keys of ScenarioFlagGroups are stored in the conf DB too
inline constexpr FlagGroupKey flagGroupKeys[] = {
    { FirewallConf::FlagFilterEnabled, "filterEnabled" },
    { FirewallConf::FlagBlockTraffic, "blockTraffic" },
    { FirewallConf::FlagBlockTraffic, "blockLanTraffic" },
    { FirewallConf::FlagBlockTraffic, "blockInetTraffic" },
    { FirewallConf::FlagFilterMode, "allowAllNew" },
    { FirewallConf::FlagFilterMode, "askToConnect" },
    { FirewallConf::FlagFilterMode, "appBlockAll" },
    { FirewallConf::FlagFilterMode, "appAllowAll" },
    { FirewallConf::FlagFilterLocals, "filterLocals" },
    { FirewallConf::FlagFilterLocals, "filterLocalNet" },
    { FirewallConf::FlagSpeedLimiter, "speedLimiterEnabled" },
    { FirewallConf::FlagProxyEnabled, "proxyEnabled" },
    { FirewallConf::FlagActivePeriod, "activePeriodEnabled" },
    { FirewallConf::FlagActivePeriod, "activePeriodId" },
    { FirewallConf::FlagDefaultProxy, "defaultProxyAll" },
    { FirewallConf::FlagDefaultProxy, "defaultProxyId" },
    { FirewallConf::FlagScenario, "scenarioId" },
};

QVariantMap flagsByGroups(const QVariantMap &flags, FirewallConf::FlagGroups groups)
{
    QVariantMap map;

    for (const auto &item : flagGroupKeys) {
        const auto it = flags.constFind(item.key);
        if (groups.testFlag(item.group) && it != flags.constEnd()) {
            map.insert(item.key, it.value());
        }
    }

    return map;
}

int addressListGroupIndex(FirewallConf::AddressList list)
{
    return list / 2;
}

bool isAddressListExclude(FirewallConf::AddressList list)
{
    return (list % 2) != 0;
}

}

FirewallConf::FirewallConf(QObject *parent) : QObject(parent)
{
    setupAddressGroups();
}

FirewallConf::FirewallConf(const QVariantMap &scenarioFlags) : FirewallConf()
{
    setScenarioFlags(scenarioFlags);
}

int FirewallConf::blockTrafficIndex() const
{
    if (m_blockTraffic)
        return BlockTrafficAll;
    if (m_blockInetTraffic)
        return m_blockLanTraffic ? BlockTrafficInetLan : BlockTrafficInet;
    if (m_blockLanTraffic)
        return BlockTrafficLan;
    return BlockTrafficNone;
}

void FirewallConf::setBlockTrafficIndex(int index)
{
    if (index == blockTrafficIndex())
        return;

    m_blockTraffic = false;
    m_blockLanTraffic = false;
    m_blockInetTraffic = false;

    switch (index) {
    case BlockTrafficAll: { // Block All Traffic
        m_blockTraffic = true;
    } break;
    case BlockTrafficInetLan: { // Block Internet & LAN Traffic
        m_blockInetTraffic = true;
        m_blockLanTraffic = true;
    } break;
    case BlockTrafficInet: { // Block Internet Traffic
        m_blockInetTraffic = true;
    } break;
    case BlockTrafficLan: { // Block LAN Traffic
        m_blockLanTraffic = true;
    } break;
    case BlockTrafficNone: { // Disabled
    } break;
    }
}

FirewallConf::FilterMode FirewallConf::filterMode() const
{
    if (m_allowAllNew)
        return ModeAutoLearn;
    if (m_askToConnect)
        return ModeAskToConnect;
    if (m_appBlockAll)
        return ModeBlockAll;
    if (m_appAllowAll)
        return ModeAllowAll;
    return ModeIgnore;
}

void FirewallConf::setFilterMode(FirewallConf::FilterMode mode)
{
    if (mode == filterMode())
        return;

    m_allowAllNew = false;
    m_askToConnect = false;
    m_appBlockAll = false;
    m_appAllowAll = false;

    switch (mode) {
    case ModeAutoLearn: {
        m_allowAllNew = true;
        m_appBlockAll = true;
    } break;
    case ModeAskToConnect: {
        m_askToConnect = true;
        m_appBlockAll = true;
    } break;
    case ModeBlockAll: {
        m_appBlockAll = true;
    } break;
    case ModeAllowAll: {
        m_appAllowAll = true;
    } break;
    }
}

QStringList FirewallConf::blockTrafficNames()
{
    // Sync with BlockTrafficType
    return { tr("No Block"), tr("Block Internet Traffic"), tr("Block LAN Traffic"),
        tr("Block Internet and LAN Traffic"), tr("Block All Traffic (incl. Localhost)") };
}

QStringList FirewallConf::blockTrafficIconPaths()
{
    return { ":/icons/computer_allow.png", ":/icons/global_telecom_block.png",
        ":/icons/hostname_block.png", ":/icons/global_telecom_hostname_block.png",
        ":/icons/computer_block.png" };
}

QStringList FirewallConf::filterModeNames()
{
    // Sync with enum FilterMode
    return { tr("Auto-Learn"), tr("Ask to Connect"), tr("Block, if not allowed"),
        tr("Allow, if not blocked"), tr("Ignore, if not blocked or allowed") };
}

QStringList FirewallConf::filterModeIconPaths()
{
    return { ":/icons/lightbulb.png", ":/icons/ask.png", ":/icons/deny.png",
        ":/icons/accept.png", ":/icons/road_sign.png" };
}

FirewallConf::AddressList FirewallConf::addressList(int groupIndex, bool isExclude)
{
    return AddressList(groupIndex * 2 + (isExclude ? 1 : 0));
}

QStringList FirewallConf::addressListNames()
{
    // Sync with enum AddressList
    return { tr("Internet Addresses"), tr("Local Network Addresses"), tr("Allow Addresses"),
        tr("Block Addresses") };
}

quint32 FirewallConf::addressListZones(AddressList list) const
{
    const AddressGroup *addressGroup = m_addressGroups.at(addressListGroupIndex(list));

    return isAddressListExclude(list) ? addressGroup->excludeZones() : addressGroup->includeZones();
}

void FirewallConf::setAddressListZones(AddressList list, quint32 zones)
{
    AddressGroup *addressGroup = m_addressGroups.at(addressListGroupIndex(list));

    if (isAddressListExclude(list)) {
        addressGroup->setExcludeZones(zones);
    } else {
        addressGroup->setIncludeZones(zones);
    }
}

void FirewallConf::removeAddressListsZones(quint32 zonesMask)
{
    for (AddressGroup *addressGroup : addressGroups()) {
        addressGroup->removeZones(zonesMask);
    }
}

QString FirewallConf::addressListText(AddressList list) const
{
    const AddressGroup *addressGroup = m_addressGroups.at(addressListGroupIndex(list));

    return isAddressListExclude(list) ? addressGroup->excludeText() : addressGroup->includeText();
}

void FirewallConf::setAddressListText(AddressList list, const QString &text)
{
    AddressGroup *addressGroup = m_addressGroups.at(addressListGroupIndex(list));

    if (isAddressListExclude(list)) {
        addressGroup->setExcludeText(text);
    } else {
        addressGroup->setIncludeText(text);
    }
}

void FirewallConf::setupDefaultAddressGroups()
{
    AddressGroup *lanGroup = lanAddressGroup();
    lanGroup->setExcludeText(NetUtil::localIpNetworksText());
}

void FirewallConf::setupAddressGroups()
{
    m_addressGroups.append(new AddressGroup(this));
    m_addressGroups.append(new AddressGroup(this));
}

void FirewallConf::copyFlags(const FirewallConf &o)
{
    m_editedFlags = o.editedFlags();
    m_editedFlagGroups = o.m_editedFlagGroups;

    m_bootFilter = o.bootFilter();
    m_stealthMode = o.stealthMode();
    m_traceEvents = o.traceEvents();
    m_filterEnabled = o.filterEnabled();
    m_filterLocals = o.filterLocals();
    m_filterLocalNet = o.filterLocalNet();
    m_blockTraffic = o.blockTraffic();
    m_blockLanTraffic = o.blockLanTraffic();
    m_blockInetTraffic = o.blockInetTraffic();
    m_blockDnsPorts = o.blockDnsPorts();
    m_allowAllNew = o.allowAllNew();
    m_askToConnect = o.askToConnect();
    m_askToConnectSeconds = o.askToConnectSeconds();
    m_groupBlocked = o.groupBlocked();
    m_speedLimiterEnabled = o.speedLimiterEnabled();
    m_proxyEnabled = o.proxyEnabled();
    m_defaultProxy = o.defaultProxy();
    m_dnsForwarderEnabled = o.dnsForwarderEnabled();

    m_logStat = o.logStat();
    m_logStatNoFilter = o.logStatNoFilter();
    m_logStatReinjected = o.logStatReinjected();
    m_logApp = o.logApp();

    m_logAllowedConn = o.logAllowedConn();
    m_logBlockedConn = o.logBlockedConn();
    m_logAlertedConn = o.logAlertedConn();
    m_logDnsQueries = o.logDnsQueries();

    m_appBlockAll = o.appBlockAll();
    m_appAllowAll = o.appAllowAll();

    m_activePeriodEnabled = o.activePeriodEnabled();
    m_activePeriodId = o.activePeriodId();
    m_scenarioId = o.scenarioId();
}

void FirewallConf::copy(const FirewallConf &o)
{
    int addrGroupIndex = 0;
    for (const AddressGroup *ag : o.addressGroups()) {
        AddressGroup *addressGroup = m_addressGroups.at(addrGroupIndex++);
        addressGroup->copy(*ag);
    }

    copyFlags(o);
}

void FirewallConf::takeUneditedFlags(const FirewallConf &savedConf)
{
    mergeFlags(savedConf, flagsToSaveToVariant());
}

void FirewallConf::mergeFlags(const FirewallConf &o, const QVariant &v)
{
    QVariantMap flags = o.flagsToVariant().toMap();
    flags.insert(v.toMap());

    flagsFromVariant(flags);
}

QVariant FirewallConf::flagsToVariant() const
{
    QVariantMap map;

    map["bootFilter"] = bootFilter();
    map["stealthMode"] = stealthMode();
    map["traceEvents"] = traceEvents();
    map["filterEnabled"] = filterEnabled();
    map["filterLocals"] = filterLocals();
    map["filterLocalNet"] = filterLocalNet();
    map["blockTraffic"] = blockTraffic();
    map["blockLanTraffic"] = blockLanTraffic();
    map["blockInetTraffic"] = blockInetTraffic();
    map["blockDnsPorts"] = blockDnsPorts();
    map["allowAllNew"] = allowAllNew();
    map["askToConnect"] = askToConnect();
    map["askToConnectSeconds"] = askToConnectSeconds();
    map["groupBlocked"] = groupBlocked();
    map["speedLimiterEnabled"] = speedLimiterEnabled();
    map["proxyEnabled"] = proxyEnabled();
    map["defaultProxyAll"] = defaultProxy().allPrograms;
    map["defaultProxyId"] = defaultProxy().proxyId;
    map["dnsForwarderEnabled"] = dnsForwarderEnabled();

    map["logStat"] = logStat();
    map["logStatNoFilter"] = logStatNoFilter();
    map["logStatReinjected"] = logStatReinjected();
    map["logApp"] = logApp();

    map["logAllowedConn"] = logAllowedConn();
    map["logBlockedConn"] = logBlockedConn();
    map["logAlertedConn"] = logAlertedConn();
    map["logDnsQueries"] = logDnsQueries();

    map["appBlockAll"] = appBlockAll();
    map["appAllowAll"] = appAllowAll();

    map["activePeriodEnabled"] = activePeriodEnabled();
    map["activePeriodId"] = activePeriodId();
    map["scenarioId"] = scenarioId();

    return map;
}

void FirewallConf::flagsFromVariant(const QVariant &v)
{
    const QVariantMap map = v.toMap();

    m_bootFilter = map["bootFilter"].toBool();
    m_stealthMode = map["stealthMode"].toBool();
    m_traceEvents = map["traceEvents"].toBool();
    m_filterEnabled = map["filterEnabled"].toBool();
    m_filterLocals = map["filterLocals"].toBool();
    m_filterLocalNet = map["filterLocalNet"].toBool();
    m_blockTraffic = map["blockTraffic"].toBool();
    m_blockLanTraffic = map["blockLanTraffic"].toBool();
    m_blockInetTraffic = map["blockInetTraffic"].toBool();
    m_blockDnsPorts = map["blockDnsPorts"].toBool();
    m_allowAllNew = map["allowAllNew"].toBool();
    m_askToConnect = map["askToConnect"].toBool();
    m_askToConnectSeconds = map["askToConnectSeconds"].toUInt();
    m_groupBlocked = map["groupBlocked"].toBool();
    m_speedLimiterEnabled = map["speedLimiterEnabled"].toBool();
    m_proxyEnabled = map["proxyEnabled"].toBool();
    m_defaultProxy.allPrograms = map["defaultProxyAll"].toBool();
    m_defaultProxy.proxyId = map["defaultProxyId"].toUInt();
    m_dnsForwarderEnabled = map["dnsForwarderEnabled"].toBool();

    m_logApp = map["logApp"].toBool();
    m_logStat = map["logStat"].toBool();
    m_logStatNoFilter = map["logStatNoFilter"].toBool();
    m_logStatReinjected = map["logStatReinjected"].toBool();

    m_logAllowedConn = map["logAllowedConn"].toBool();
    m_logBlockedConn = map["logBlockedConn"].toBool();
    m_logAlertedConn = map["logAlertedConn"].toBool();
    m_logDnsQueries = map["logDnsQueries"].toBool();

    m_appBlockAll = map["appBlockAll"].toBool();
    m_appAllowAll = map["appAllowAll"].toBool();

    m_activePeriodEnabled = map["activePeriodEnabled"].toBool();
    m_activePeriodId = map["activePeriodId"].toUInt();
    m_scenarioId = map["scenarioId"].toUInt();
}

QVariant FirewallConf::flagsToSaveToVariant() const
{
    if (!flagsEdited())
        return {};

    QVariantMap flags = flagsToVariant().toMap();

    for (const auto &item : flagGroupKeys) {
        if (!flagEdited(item.group)) {
            flags.remove(item.key);
        }
    }

    return flags;
}

QVariantMap FirewallConf::scenarioFlags() const
{
    return flagsByGroups(flagsToVariant().toMap(), ScenarioFlagGroups);
}

void FirewallConf::setScenarioFlags(const QVariantMap &flags)
{
    mergeFlags(*this, flagsByGroups(flags, ScenarioFlagGroups));
}

QVariantMap FirewallConf::editedScenarioFlags(
        const QVariantMap &flags, const QVariantMap &originalFlags)
{
    FlagGroups groups;

    for (const auto &item : flagGroupKeys) {
        if (flags.value(item.key) != originalFlags.value(item.key)) {
            groups |= item.group;
        }
    }

    return flagsByGroups(flags, groups & ScenarioFlagGroups);
}

QVariant FirewallConf::addressesToVariant() const
{
    QVariantList addresses;
    for (const AddressGroup *addressGroup : addressGroups()) {
        addresses.append(addressGroup->toVariant());
    }
    return addresses;
}

void FirewallConf::addressesFromVariant(const QVariant &v)
{
    const QVariantList addresses = v.toList();
    int addrGroupIndex = 0;
    for (const QVariant &av : addresses) {
        AddressGroup *addressGroup = m_addressGroups.at(addrGroupIndex++);
        addressGroup->fromVariant(av);
    }
}

QVariant FirewallConf::toVariant(const IniOptions &ini, bool onlyEdited) const
{
    QVariantMap map;

    const EditedFlags flags = onlyEdited ? editedFlags() : AllEdited;

    if (onlyEdited) {
        map = editedFlagsToVariant(flags).toMap();
    }

    if ((flags & OptEdited) != 0) {
        map["addressGroups"] = addressesToVariant();
    }

    if ((flags & FlagsEdited) != 0) {
        map["flags"] = onlyEdited ? flagsToSaveToVariant() : flagsToVariant();
    }

    if ((flags & (IniEdited | TaskEdited)) != 0) {
        const QVariantMap iniMap = ini.map();
        if (!iniMap.isEmpty()) {
            map["ini"] = iniMap;
        }
    }

    return map;
}

void FirewallConf::fromVariant(IniOptions &ini, const QVariant &v, bool onlyEdited)
{
    const QVariantMap map = v.toMap();

    resetEdited(onlyEdited ? FirewallConf::EditedFlags(editedFlagsFromVariant(v))
                           : FirewallConf::AllEdited);

    if (optEdited()) {
        addressesFromVariant(map["addressGroups"]);
    }

    if (flagsEdited()) {
        mergeFlags(*this, map["flags"]);
    }

    if (iniEdited() || taskEdited()) {
        ini.setMap(map["ini"].toMap());
    }
}

QVariant FirewallConf::editedFlagsToVariant(uint editedFlags)
{
    QVariantMap map;

    map["editedFlags"] = editedFlags;

    return map;
}

uint FirewallConf::editedFlagsFromVariant(const QVariant &v)
{
    const QVariantMap map = v.toMap();

    return map["editedFlags"].toUInt();
}
