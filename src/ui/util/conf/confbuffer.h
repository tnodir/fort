#ifndef CONFBUFFER_H
#define CONFBUFFER_H

#include <QByteArray>

#include <conf/firewallconf.h>
#include <util/conf/confappswalker.h>
#include <util/conf/confgroupswalker.h>
#include <util/conf/confruleswalker.h>
#include <util/conf/confspeedlimitswalker.h>

#include "confdata.h"
#include "hostrefs.h"
#include "ruletextparser.h"

class AddressGroup;
class EnvManager;

struct HostMatch;
struct RuleFilterError;

class ConfBuffer : public QObject
{
    Q_OBJECT

public:
    explicit ConfBuffer(const QByteArray &buffer = {}, QObject *parent = nullptr);

    QString errorMessage() const { return m_errorMessage; }

    bool hasError() const { return !errorMessage().isEmpty(); }

    // Of the last rule's text written or validated
    const RuleTextError &ruleTextError() const { return m_ruleTextError; }

    const QByteArray &buffer() const { return m_buffer; }
    QByteArray &buffer() { return m_buffer; }

    const char *data() const { return buffer().constData(); }
    char *data() { return m_buffer.data(); }

    const char *dataOrNull() const { return buffer().isEmpty() ? nullptr : data(); }

    // Without the references set the buffer's own ones are used: only to validate the text
    void setHostRefs(HostRefs *v) { m_hostRefs = v; }

    // The Apps' default Proxy: writeConf() sets it by the conf
    void setDefaultProxy(const DefaultProxy &v) { m_defaultProxy = v; }

    // The Proxies' Zones referenced by their Apps: writeConf() sets them by the state
    void setProxies(const FORT_CONF_PROXIES &v) { m_proxies = v; }

    // The Programs' file change checks: writeConf() sets them by the state
    void setFileChangeAskMode(IniOptions::FileChangeAskMode v) { m_fileChangeAskMode = v; }

public slots:
    void writeVersion();

    void writeServices(const QVector<ServiceInfo> &services, int processCount);

    bool writeConf(const FirewallConf &conf, const ConfAppsWalker *confAppsWalker,
            EnvManager *envManager, const ConfDriverState &state = {});
    void writeFlags(const FirewallConf &conf, const ConfDriverState &state);
    bool writeAppEntry(const App &app, bool isNew = false);

    void writeZone(const IpRange &ipRange);
    void writeZones(quint32 zonesMask, quint32 enabledMask, quint32 dataSize,
            const QList<QByteArray> &zonesData);
    void writeZoneFlag(int zoneId, bool enabled);
    bool writeHostIps(const HostMatch &match, quint32 ttl, const ip4_arr_t &ip4Array,
            const ip6_arr_t &ip6Array);

    bool loadZone(IpRange &ipRange);

    bool writeRules(const ConfRulesWalker &confRulesWalker);
    void writeRuleFlag(int ruleId, bool enabled);

    bool validateRuleText(const QString &ruleText);

    void writeGroups(const ConfGroupsWalker &confGroupsWalker, quint32 activeMask);
    void writeGroupFlags(quint32 activeMask);

    void writeSpeedLimits(const ConfSpeedLimitsWalker &confSpeedLimitsWalker, quint32 activeMask);
    void writeSpeedLimitFlags(quint32 enabledMask);

    void writePeriods(quint64 activeMask);

    void writeProcAllow(quint32 processId, quint32 seconds);
    void writeProcPublishers(const QVector<FORT_PROC_PUBLISHER> &procs);

    // The process's TCP connection to the remote, read back with its proxy by the driver
    void writeProcProxy(
            quint32 processId, const ip_addr_t &remoteIp, bool isIPv6, quint16 remotePort);

private:
    void setErrorMessage(const QString &errorMessage) { m_errorMessage = errorMessage; }

    bool parseAddressList(IpRange &ipRange, const QString &text, FirewallConf::AddressList list);

    bool parseAddressGroups(const QList<AddressGroup *> &addressGroups, ParseAddressGroupsArgs &ad,
            quint32 &addressGroupsSize);

    void parseUnknownAppsProxy(AppParseOptions &opt);
    bool parseExeApps(
            EnvManager &envManager, const ConfAppsWalker *confAppsWalker, AppParseOptions &opt);

    bool parseTrustedPublishers(const ConfAppsWalker *confAppsWalker, AppParseOptions &opt);

    bool parseAppsText(EnvManager &envManager, App &app, AppParseOptions &opt);

    bool parseAppLine(App &app, const QStringView line, AppParseOptions &opt);

    bool addApp(const App &app, bool isNew, appdata_map_t &appsMap, quint32 &appsSize);
    bool addPublisherApp(const App &app, bool isPrefix, AppParseOptions &opt);
    bool makeAppEntry(const App &app, const QString &appPath, bool isNew, AppEntryData &entryData);

    bool parseAppRefsRule(const App &app, const QString &appPath, QByteArray &ruleData);
    void addProxyZones(quint8 proxyId);
    bool parseAppRule(const App &app, QByteArray &ruleData);

    bool writeRule(const Rule &rule, const WalkRulesArgs &wra);
    bool writeRuleData(const Rule &rule, const QByteArray &ruleSet = {});
    bool writeRuleText(const QString &ruleText, int &filtersCount);
    bool writeRuleFilter(const RuleFilter &ruleFilter, RuleFilterError &error);
    bool writeRuleFilterList(const RuleFilter &ruleListFilter, RuleFilterError &error);
    bool writeRuleFilterValues(const RuleFilter &ruleFilter, RuleFilterError &error);

    bool setRuleTextError(const RuleTextError &error, const QString &ruleText);

    // "Line 2, column 5: Bad Port", without the place for the error of the whole text
    static QString ruleTextErrorMessage(const RuleTextError &error, const QString &ruleText);

private:
    IniOptions::FileChangeAskMode m_fileChangeAskMode = IniOptions::FileChangeAskPublisher;
    DefaultProxy m_defaultProxy;

    HostRefs *m_hostRefs = &m_ownHostRefs;

    QString m_errorMessage;

    RuleTextError m_ruleTextError;

    QByteArray m_buffer;

    HostRefs m_ownHostRefs;

    FORT_CONF_PROXIES m_proxies = {};
};

#endif // CONFBUFFER_H
