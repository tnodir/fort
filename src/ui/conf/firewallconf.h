#ifndef FIREWALLCONF_H
#define FIREWALLCONF_H

#include <QObject>
#include <QVariant>

#include "defaultproxy.h"
#include "inioptions.h"
#include "scenario.h"

class AddressGroup;

class FirewallConf : public QObject
{
    Q_OBJECT

public:
    enum EditedFlag {
        NoneEdited = 0,
        OptEdited = (1 << 0),
        FlagsEdited = (1 << 1),
        AutoLearnOff = (1 << 2),
        IniEdited = (1 << 3),
        TaskEdited = (1 << 4),
        AllEdited = (OptEdited | FlagsEdited | IniEdited | TaskEdited),
    };
    Q_ENUM(EditedFlag)
    Q_DECLARE_FLAGS(EditedFlags, EditedFlag)

    // The flags changing outside the Options window, saved from it only when edited.
    // A group is saved whole: e.g. a Filter Mode's flags mixed with the saved ones make another
    // mode
    enum FlagGroup {
        NoFlagGroups = 0,
        FlagFilterEnabled = (1 << 0),
        FlagBlockTraffic = (1 << 1),
        FlagFilterMode = (1 << 2),
        FlagFilterLocals = (1 << 3),
        FlagSpeedLimiter = (1 << 4),
        FlagProxyEnabled = (1 << 5),
        FlagActivePeriod = (1 << 6),
        FlagDefaultProxy = (1 << 7),
        FlagScenario = (1 << 8),
        AllFlagGroups = (1 << 9) - 1,
        // Of scenarioFlags()
        ScenarioFlagGroups = FlagBlockTraffic | FlagFilterMode | FlagFilterLocals | FlagSpeedLimiter
                | FlagProxyEnabled,
    };
    Q_DECLARE_FLAGS(FlagGroups, FlagGroup)

    enum BlockTrafficType {
        BlockTrafficInvalid = -1,
        BlockTrafficNone = 0,
        BlockTrafficInet,
        BlockTrafficLan,
        BlockTrafficInetLan,
        BlockTrafficAll,
    };
    Q_ENUM(BlockTrafficType)

    enum FilterMode {
        ModeInvalid = -1,
        ModeAutoLearn = 0,
        ModeAskToConnect,
        ModeBlockAll,
        ModeAllowAll,
        ModeIgnore,
    };
    Q_ENUM(FilterMode)

    // Sync with addressGroups(): each one's include and exclude lists
    enum AddressList {
        AddressListInet = 0, // hidden: Include All
        AddressListLan,
        AddressListAllowInet,
        AddressListBlockInet,
    };

    explicit FirewallConf(QObject *parent = nullptr);
    explicit FirewallConf(const QVariantMap &scenarioFlags);

    EditedFlags editedFlags() const { return EditedFlags(m_editedFlags); }

    bool optEdited() const { return (m_editedFlags & OptEdited) != 0; }
    void setOptEdited() { m_editedFlags |= OptEdited; }

    bool flagsEdited() const { return (m_editedFlags & FlagsEdited) != 0; }
    bool flagEdited(FlagGroup group) const { return (m_editedFlagGroups & group) != 0; }
    void setFlagsEdited(FlagGroups groups)
    {
        m_editedFlags |= FlagsEdited;
        m_editedFlagGroups |= groups;
    }

    void setAutoLearnOff() { m_editedFlags |= AutoLearnOff; }

    bool iniEdited() const { return (m_editedFlags & IniEdited) != 0; }
    void setIniEdited() { m_editedFlags |= IniEdited; }

    bool taskEdited() const { return (m_editedFlags & TaskEdited) != 0; }
    void setTaskEdited() { m_editedFlags |= TaskEdited; }

    bool anyEdited() const { return m_editedFlags != NoneEdited; }
    void resetEdited(EditedFlags v = NoneEdited)
    {
        m_editedFlags = v;
        m_editedFlagGroups = v.testFlag(FlagsEdited) ? AllFlagGroups : NoFlagGroups;
    }

    bool bootFilter() const { return m_bootFilter; }
    void setBootFilter(bool v) { m_bootFilter = v; }

    bool stealthMode() const { return m_stealthMode; }
    void setStealthMode(bool v) { m_stealthMode = v; }

    bool traceEvents() const { return m_traceEvents; }
    void setTraceEvents(bool v) { m_traceEvents = v; }

    bool filterEnabled() const { return m_filterEnabled; }
    void setFilterEnabled(bool v) { m_filterEnabled = v; }

    bool filterLocals() const { return m_filterLocals; }
    void setFilterLocals(bool v) { m_filterLocals = v; }

    bool filterLocalNet() const { return m_filterLocalNet; }
    void setFilterLocalNet(bool v) { m_filterLocalNet = v; }

    bool blockTraffic() const { return m_blockTraffic; }
    void setBlockTraffic(bool v) { m_blockTraffic = v; }

    bool blockLanTraffic() const { return m_blockLanTraffic; }
    void setBlockLanTraffic(bool v) { m_blockLanTraffic = v; }

    bool blockInetTraffic() const { return m_blockInetTraffic; }
    void setBlockInetTraffic(bool v) { m_blockInetTraffic = v; }

    bool blockDnsPorts() const { return m_blockDnsPorts; }
    void setBlockDnsPorts(bool v) { m_blockDnsPorts = v; }

    bool allowAllNew() const { return m_allowAllNew; }
    void setAllowAllNew(bool v) { m_allowAllNew = v; }

    bool askToConnect() const { return m_askToConnect; }
    void setAskToConnect(bool v) { m_askToConnect = v; }

    quint16 askToConnectSeconds() const { return m_askToConnectSeconds; }
    void setAskToConnectSeconds(quint16 v) { m_askToConnectSeconds = v; }

    bool groupBlocked() const { return m_groupBlocked; }
    void setGroupBlocked(bool v) { m_groupBlocked = v; }

    bool speedLimiterEnabled() const { return m_speedLimiterEnabled; }
    void setSpeedLimiterEnabled(bool v) { m_speedLimiterEnabled = v; }

    bool proxyEnabled() const { return m_proxyEnabled; }
    void setProxyEnabled(bool v) { m_proxyEnabled = v; }

    const DefaultProxy &defaultProxy() const { return m_defaultProxy; }
    void setDefaultProxy(const DefaultProxy &v) { m_defaultProxy = v; }

    bool dnsForwarderEnabled() const { return m_dnsForwarderEnabled; }
    void setDnsForwarderEnabled(bool v) { m_dnsForwarderEnabled = v; }

    bool logStat() const { return m_logStat; }
    void setLogStat(bool v) { m_logStat = v; }

    bool logStatNoFilter() const { return m_logStatNoFilter; }
    void setLogStatNoFilter(bool v) { m_logStatNoFilter = v; }

    bool logStatReinjected() const { return m_logStatReinjected; }
    void setLogStatReinjected(bool v) { m_logStatReinjected = v; }

    bool logApp() const { return m_logApp; }
    void setLogApp(bool v) { m_logApp = v; }

    bool logAllowedConn() const { return m_logAllowedConn; }
    void setLogAllowedConn(bool v) { m_logAllowedConn = v; }

    bool logBlockedConn() const { return m_logBlockedConn; }
    void setLogBlockedConn(bool v) { m_logBlockedConn = v; }

    bool logAlertedConn() const { return m_logAlertedConn; }
    void setLogAlertedConn(bool v) { m_logAlertedConn = v; }

    bool logDnsQueries() const { return m_logDnsQueries; }
    void setLogDnsQueries(bool v) { m_logDnsQueries = v; }

    bool appBlockAll() const { return m_appBlockAll; }
    void setAppBlockAll(bool appBlockAll) { m_appBlockAll = appBlockAll; }

    bool appAllowAll() const { return m_appAllowAll; }
    void setAppAllowAll(bool appAllowAll) { m_appAllowAll = appAllowAll; }

    int blockTrafficIndex() const;
    void setBlockTrafficIndex(int index); // the same one keeps its flags as is

    FirewallConf::FilterMode filterMode() const;
    void setFilterMode(FirewallConf::FilterMode mode); // the same one keeps its flags as is

    static QStringList blockTrafficNames();
    static QStringList blockTrafficIconPaths();

    static QStringList filterModeNames();
    static QStringList filterModeIconPaths();

    bool activePeriodEnabled() const { return m_activePeriodEnabled; }
    void setActivePeriodEnabled(bool v) { m_activePeriodEnabled = v; }

    quint8 activePeriodId() const { return m_activePeriodId; }
    void setActivePeriodId(quint8 v) { m_activePeriodId = v; }

    quint8 scenarioId() const { return m_scenarioId; }
    void setScenarioId(quint8 v) { m_scenarioId = v; }

    static AddressList addressList(int groupIndex, bool isExclude);
    static QStringList addressListNames();

    AddressGroup *lanAddressGroup() const { return m_addressGroups.at(0); }
    AddressGroup *inetAddressGroup() const { return m_addressGroups.at(1); }

    quint32 addressListZones(AddressList list) const;
    void setAddressListZones(AddressList list, quint32 zones);

    // Not edited: the removed Zones are cleared in the DB already
    void removeAddressListsZones(quint32 zonesMask);

    QString addressListText(AddressList list) const;
    void setAddressListText(AddressList list, const QString &text);

    const QList<AddressGroup *> &addressGroups() const { return m_addressGroups; }

    void copyFlags(const FirewallConf &o);
    void copy(const FirewallConf &o);

    void takeUneditedFlags(const FirewallConf &savedConf);

    QVariant toVariant(const IniOptions &ini, bool onlyEdited = false) const;
    void fromVariant(IniOptions &ini, const QVariant &v, bool onlyEdited = false);

    // The flags' map by their names
    QVariant flagsToVariant() const;
    void flagsFromVariant(const QVariant &v);

    // The flags' map without the groups not edited
    QVariant flagsToSaveToVariant() const;

    // The Scenario's flags by their names; the ones missing in the map aren't changed
    QVariantMap scenarioFlags() const;
    void setScenarioFlags(const QVariantMap &flags);

    // The Scenario's groups with an edited flag
    static QVariantMap editedScenarioFlags(
            const QVariantMap &flags, const QVariantMap &originalFlags);

    static QVariant editedFlagsToVariant(uint editedFlags);
    static uint editedFlagsFromVariant(const QVariant &v);

public slots:
    void setupDefaultAddressGroups();

private:
    void setupAddressGroups();

    void mergeFlags(const FirewallConf &o, const QVariant &v);

    QVariant addressesToVariant() const;
    void addressesFromVariant(const QVariant &v);

private:
    uint m_editedFlags : 8 = AllEdited; // update all on load()!
    uint m_editedFlagGroups : 9 = AllFlagGroups;

    uint m_bootFilter : 1 = false;
    uint m_stealthMode : 1 = false;
    uint m_traceEvents : 1 = false;
    uint m_filterEnabled : 1 = true;
    uint m_filterLocals : 1 = false;
    uint m_filterLocalNet : 1 = false;
    uint m_blockTraffic : 1 = false;
    uint m_blockLanTraffic : 1 = false;
    uint m_blockInetTraffic : 1 = false;
    uint m_blockDnsPorts : 1 = false;
    uint m_allowAllNew : 1 = false;
    uint m_askToConnect : 1 = false;
    uint m_groupBlocked : 1 = true;
    uint m_speedLimiterEnabled : 1 = true;
    uint m_proxyEnabled : 1 = false;
    uint m_dnsForwarderEnabled : 1 = false;

    uint m_logStat : 1 = false;
    uint m_logStatNoFilter : 1 = false;
    uint m_logStatReinjected : 1 = false;
    uint m_logApp : 1 = false;

    uint m_logAllowedConn : 1 = false;
    uint m_logBlockedConn : 1 = false;
    uint m_logAlertedConn : 1 = false;
    uint m_logDnsQueries : 1 = false;

    uint m_appBlockAll : 1 = true;
    uint m_appAllowAll : 1 = false;

    uint m_activePeriodEnabled : 1 = false;

    quint8 m_activePeriodId = 0;
    quint8 m_scenarioId = Scenario::DefaultId; // the active one

    DefaultProxy m_defaultProxy;

    quint16 m_askToConnectSeconds = DEFAULT_ASK_TO_CONNECT_SECONDS;

    QList<AddressGroup *> m_addressGroups;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(FirewallConf::EditedFlags)
Q_DECLARE_OPERATORS_FOR_FLAGS(FirewallConf::FlagGroups)

#endif // FIREWALLCONF_H
