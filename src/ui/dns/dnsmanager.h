#ifndef DNSMANAGER_H
#define DNSMANAGER_H

#include <QObject>

#include <memory>

#include <dns/dnslistener.h>
#include <dns/dnsmulticastresolver.h>
#include <dns/dnsplainresolver.h>
#include <dns/dnsresolver.h>
#include <dns/dnsserverstest.h>
#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/net/hostmatcher.h>
#include <util/triggertimer.h>

#include "dnslocalnames.h"
#include "dnsproxyrouter.h"
#include "dnssystemqueriescheck.h"
#include "hostzonesdb.h"
#include "hostzonesfill.h"
#include "hostzonessync.h"

class DnsEtwListener;

struct DnsForwarderStatus
{
    // The exit codes of the "dns report" command: a new value goes before StatusCount
    enum Status : qint8 {
        StatusOff = 0,
        StatusStarted,
        StatusChecking, // started, the system's queries aren't known to be sent to it yet
        StatusNrptError, // started, but the system's queries aren't sent to it
        // started, but the system's queries aren't received: its NRPT rule is overridden, the
        // adapters' DNS servers aren't set to it without the rule, or its port is blocked
        StatusQueriesNotReceived,
        StatusMixedServers, // not started: the servers of different protocols are mixed
        StatusInvalidServers, // not started: the resolver can't take the servers
        StatusListenError, // not started: the port 53 can't be listened, e.g. it's busy
        // The errors of the forwarder receiving the system's queries
        StatusZonesError, // started, but the Hosts Zones' names can't be opened or written
        StatusBlockZonesError, // started, but no name is resolved: a Block Zone isn't loaded
        StatusBlockZonesNotUpdated, // started, but a Block Zone isn't updated: its names resolved
        StatusUnsupportedServers, // not started: the system doesn't support the servers' protocol
        // started, but no name is resolved: no servers and the adapters' ones are loopback only
        StatusNoAdaptersServers,
        // started, but the Programs' queries go directly, not by their Proxies: no plain servers
        StatusProxyDnsNoServers,
        // started, but the Programs' queries go directly: the DNS Client's events aren't received
        StatusProxyDnsNoEvents,
        StatusCount
    };

    bool isError() const { return status >= StatusNrptError; }

    // The system's queries are sent to it
    bool isReceiving() const { return status == StatusStarted || isReceivingError(); }

    bool isReceivingError() const
    {
        switch (status) {
        case StatusZonesError:
        case StatusBlockZonesError:
        case StatusBlockZonesNotUpdated:
        case StatusNoAdaptersServers:
        case StatusProxyDnsNoServers:
        case StatusProxyDnsNoEvents:
            return true;
        default:
            return false;
        }
    }

    bool operator==(const DnsForwarderStatus &o) const = default;

    Status status = StatusOff;
    QString errorMessage;
};

// The DNS forwarder of the service: resolves the names but the Block Zones' ones, adding the
// addresses of the referenced Hosts Zones' and host() filters' names to them in the driver before
// answering; an answer's CNAME targets and SVCB/HTTPS TargetNames are matched as its name. The
// local names are resolved by the adapters' DNS servers, the others by the upstream ones; the local
// names they fail are resolved by LLMNR and mDNS. The Programs' queries go through their Proxies
// taking the DNS queries
class DnsManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit DnsManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(DnsManager)

    bool isStarted() const { return m_adaptersResolver != nullptr; }

    // Of the forwarder by the options, set by the service
    const DnsForwarderStatus &status() const { return m_status; }

    // Of the started forwarder's and the tests' HTTP/3 servers: their QUIC is sent by the System
    const QStringList &http3ServerIps() const { return m_http3ServerIps; }

    // Windows 7's Dnscache doesn't apply the rule of the Name Resolution Policy Table
    static bool isNrptRuleIgnored();

    // The rule of a crashed service is removed by the uninstall
    static bool removeNrptRule();

    // The value of a crashed service is reverted by the uninstall
    static bool revertUnqualifiedQuery();

    void setUp() override;
    void tearDown() override;

    // The test of the upstream servers, to start after connecting to its signals; checks again that
    // the system's queries are sent to the forwarder
    virtual DnsServersTest *createServersTest(const QStringList &servers, QObject *parent);

    // Returns the Block Zones listing the name, else adds the referenced Hosts Zones and host()
    // filters listing it, which the answer's addresses are added to, when it has them
    quint32 matchName(QStringView name, bool matchRefs, HostMatch &match) const;

signals:
    void statusChanged();
    void http3ServerIpsChanged();

protected:
    void setStatus(const DnsForwarderStatus &status);

private:
    static bool addNrptRule();

    void setupConfManager();
    void setupProxyRouter();
    void setupProxyRouterFuncs(DnsEtwListener *listener);
    void setupZones();

    void setupByConf();
    void setupByConfIni();
    void setupBlockZones(quint32 zonesMask);
    void setupRedirectByNrpt(bool redirect);
    void setupUnqualifiedQuery(bool allowed);

    void start(const QStringList &servers);
    void stop();

    DnsForwarderStatus openForwarder(const QStringList &servers);
    void closeForwarder();

    DnsForwarderStatus openNrptRule();
    void closeNrptRule();

    void updateUnqualifiedQuery(bool allowed);

    void updateHttp3ServerIps();

    void startQueriesCheck();
    void recheckQueries();
    void recheckQueriesNotReceived();
    void onQueriesChecked(bool received);

    DnsForwarderStatus receivingStatus() const;
    void updateReceivingStatus();
    void setZonesError(const QString &errorMessage);
    void updateBlockZonesState(const HostZonesSource &source);

    DnsForwarderStatus::Status openResolver(const QStringList &servers);
    DnsForwarderStatus::Status openUpstreamResolver(const QStringList &servers);
    bool openAdaptersResolver();
    void closeResolver();

    void loadHosts();
    void unloadHosts();

    void openZonesSync();
    void closeZonesSync();

    void loadZones();
    void syncZones();
    void onZonesSynced(bool changed, const QString &errorMessage);
    void finishZonesSync();

    void setQueriesPaused(bool paused);

    void loadHostRefs();
    bool updateHostRefs();
    void removeZone(quint8 zoneId);

    void flushResolverCache();

    bool matchAnswer(const DnsQuery &query, const DnsAnswer &answer, HostMatch &match) const;
    bool matchAnswerName(
            const DnsQuery &query, QStringView name, bool matchRefs, HostMatch &match) const;
    bool isNameBlocked(const DnsQuery &query, QStringView name, quint32 nameZonesMask) const;

    void processQuery(const DnsClient &client, const QByteArray &data);
    void processAnswer(const DnsRequest &request, const DnsAnswer &answer);
    bool resolveMulticast(const DnsRequest &request, const DnsAnswer &answer);
    void sendAnswer(const DnsRequest &request, const DnsAnswer &answer);

    void resolveQuery(const DnsRequest &request);
    void resolveUpstream(const DnsRequest &request);
    bool isAdaptersQuery(const DnsQuery &query) const;

    quint8 checkQuery(const DnsRequest &request);
    bool checkLoopQuery(const DnsRequest &request);
    bool isUpstreamOwnQuery(const DnsQuery &query) const;
    void logLoop(const QStringList &servers);

    bool writeHostIps(const QString &name, const HostMatch &match, const DnsAddresses &addresses);
    bool writeMatchIps(const QString &name, const HostMatch &match, quint32 ttl,
            const DnsAddresses &addresses);
    void addConnHostName(const QString &name, const DnsAddresses &addresses);

    std::optional<quint8> readProcProxyId(quint32 pid, const ProxyTarget &server);

    void sendRcode(const DnsRequest &request, quint8 rcode);

private:
    bool m_loopLogged = false;
    bool m_procProxyFailed = false; // logged
    bool m_redirectByNrpt = true;
    bool m_nrptAdded = false;
    bool m_queriesChecked = false; // the first check after the rule's change finished

    // An enabled Block Zone's names failed to be loaded: the queries fail
    bool m_blockZonesFailed = false;

    // An enabled Block Zone has no cache file to load its names from: they aren't blocked
    bool m_blockZonesNotUpdated = false;

    bool m_zonesSyncing = false;
    bool m_zonesSyncPending = false;
    bool m_zonesChanged = false; // the names to match, till the syncs' end

    bool m_unqualifiedQueryAllowed = false;

    // The host() filters' names added and the Hosts Zones referenced, as loaded
    quint32 m_addedNamesCount = 0;
    quint32 m_refZonesMask = 0;

    quint32 m_blockZonesMask = 0;

    // Of the upstream servers, when they are set
    std::unique_ptr<DnsResolver> m_upstreamResolver;

    // Of the adapters' DNS servers for the local names, else for all names
    std::unique_ptr<DnsPlainResolver> m_adaptersResolver;

    std::unique_ptr<DnsMulticastResolver> m_multicastResolver;

    std::unique_ptr<HostZonesSync> m_hostZonesSync;

    DnsForwarderStatus m_status;

    // Of the Hosts Zones' DB's open or of the last sync
    QString m_zonesError;

    QStringList m_servers;
    QStringList m_http3ServerIps;

    QList<DnsServersTest *> m_serversTests;

    HostZonesDb m_hostZonesDb;
    HostZonesFill m_hostZonesFill { m_hostZonesDb };
    DnsProxyRouter m_proxyRouter { m_hostZonesDb };
    DnsSystemQueriesCheck m_queriesCheck;
    DnsLocalNames m_localNames;
    HostMatcher m_hostFiltersMatcher;

    DnsListener m_listener;

    TriggerTimer m_zonesTimer;
};

#endif // DNSMANAGER_H
