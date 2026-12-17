#ifndef DNSPROXYROUTER_H
#define DNSPROXYROUTER_H

#include <QHash>
#include <QMap>
#include <QObject>

#include <array>
#include <functional>
#include <memory>
#include <optional>

#include <dns/dnsproxyresolver.h>
#include <dns/dnsqueryprocessmatcher.h>
#include <util/classhelpers.h>

class HostZonesDb;

// Routes the DNS forwarder's queries to the upstream servers by the processes asked them: the query
// of a process whose Program's Proxy takes the DNS queries (by its networks to the first server and
// its Zones by the name) goes through it to the plain servers, the others go directly. The DNS
// Client's query events are enabled only while a Proxy takes the DNS queries
class DnsProxyRouter : public QObject
{
    Q_OBJECT

public:
    // A Proxy takes the DNS queries, but they go directly
    enum Error : qint8 {
        ErrorNone = 0,
        ErrorNoServers, // the opened servers aren't plain ones
        ErrorNoEvents, // the DNS Client's query events aren't received
    };

    // The service's data and the DNS Client's query events, replaced by the tests
    struct Funcs
    {
        // Of the enabled Proxies taking the DNS queries
        std::function<quint32()> proxyDnsMask;

        // Of the Proxies' Zones
        std::function<const FORT_CONF_PROXIES &()> proxyMasks;

        // The Proxies' servers with their addresses
        std::function<QList<ProxyServer>()> proxies;

        // The process's Proxy (0: none) for a TCP connection to the server: none on the failure
        std::function<std::optional<quint8>(quint32 pid, const ProxyTarget &server)> procProxyId;

        // The events' listener is opened
        std::function<bool()> isEventsOpened;

        // False on the failure
        std::function<bool(bool enabled)> setQueryEventsEnabled;

        // The listener's session is stopped by another process, till reopened
        std::function<bool()> isSessionLost;
    };

    explicit DnsProxyRouter(const HostZonesDb &hostZonesDb, QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(DnsProxyRouter)

    void setFuncs(const Funcs &v) { m_funcs = v; }

    // The queries are routed by their processes
    bool isEnabled() const { return m_matcher != nullptr; }

    Error error() const { return m_error; }

    // Of the tests: null when not created by a query
    const DnsProxyResolver *createdProxyResolver(quint8 proxyId) const
    {
        return m_proxyResolvers[proxyId - 1].get();
    }

    // By the upstream servers: the queries are routed through the Proxies to the plain ones only
    void open(const QStringList &servers);
    void close(); // the pending queries are dropped

    // Of the Proxies' options: the pending queries go directly when the routing stops
    void update();

    // Of the driver's conf: the Programs, their Proxies
    void clearProcProxyIds();

    // The process exited: its id may be reused
    void removeProcProxyId(quint32 pid);

    // The Proxy's server is removed, changed or its addresses refreshed
    void updateProxyResolvers();

    // Of the listener's session lost or reopened
    void updateState();

    // A loop: a local proxy to the listener's address
    bool isOwnQuery(const DnsQuery &query) const;

    // Of the non-local names, while enabled: directly at once without the query events
    void resolve(const DnsRequest &request);

    // The DNS Client's query event, taken while enabled
    void addQueryEvent(const DnsQueryEvent &event);

    // The flushes' round requested is done
    void onFlushed();

signals:
    void errorChanged();

    // Of the DNS Client's query events
    void flushRequested();

    void routedDirectly(const DnsRequest &request);

    // By the Proxy
    void resolved(const DnsRequest &request, const DnsAnswer &answer);

private:
    bool isProxyDnsUsed() const { return m_opened && m_proxyDnsMask != 0; }
    bool canRoute() const;

    Error routeError() const;
    bool isEventsReceived() const;

    void updateError();
    void retryQueryEvents();

    void updateMatcher();
    void openMatcher();
    void closeMatcher();

    void routeRequestsDirectly();

    DnsProxyResolver *proxyResolver(quint8 proxyId);

    void onQueryMatched(quint64 queryId, quint32 pid);

    // 0: directly
    quint8 queryProxyId(quint32 pid, const QString &name);
    quint8 processProxyId(quint32 pid);
    bool isProxyZonesNameSkipped(quint8 proxyId, const QString &name) const;

    void refuseQuery(const DnsRequest &request);

private:
    bool m_opened = false;
    bool m_queryEventsFailed = false;

    Error m_error = ErrorNone;

    quint32 m_proxyDnsMask = 0; // of the enabled Proxies

    quint64 m_lastQueryId = 0;

    const HostZonesDb &m_hostZonesDb;

    QList<ProxyTarget> m_servers; // the plain ones; the first one's address for the networks

    QMap<quint64, DnsRequest> m_requests; // waiting for their processes, by the queries' ids

    // By the processes' ids, till their exit: a process's proxy may change with its new conf only
    QHash<quint32, quint8> m_procProxyIds;

    Funcs m_funcs;

    std::unique_ptr<DnsQueryProcessMatcher> m_matcher;

    std::array<std::unique_ptr<DnsProxyResolver>, FORT_CONF_PROXY_MAX> m_proxyResolvers;
};

#endif // DNSPROXYROUTER_H
