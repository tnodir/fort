#include "dnsproxyrouter.h"

#include <algorithm>

#include <ares.h>

#include <dns/dnsetwlistener.h>

#include <driver/drivercommon.h>

#include "hostzonesdb.h"

DnsProxyRouter::DnsProxyRouter(const HostZonesDb &hostZonesDb, QObject *parent) :
    QObject(parent), m_hostZonesDb(hostZonesDb)
{
}

void DnsProxyRouter::open(const QStringList &servers)
{
    m_opened = true;

    m_servers = DnsProxyResolver::parseServers(servers);

    updateState();
}

void DnsProxyRouter::close()
{
    m_opened = false;

    m_servers.clear();
    m_requests.clear();

    clearProcProxyIds();

    updateState();

    for (auto &resolver : m_proxyResolvers) {
        resolver.reset();
    }
}

void DnsProxyRouter::update()
{
    m_proxyDnsMask = m_funcs.proxyDnsMask();

    updateState();
    updateProxyResolvers();
}

void DnsProxyRouter::clearProcProxyIds()
{
    m_procProxyIds.clear();
}

void DnsProxyRouter::removeProcProxyId(quint32 pid)
{
    m_procProxyIds.remove(pid);
}

// Also of the Proxy's DNS option turned off
void DnsProxyRouter::updateProxyResolvers()
{
    const QList<ProxyServer> proxies = m_funcs.proxies();

    for (auto &resolver : m_proxyResolvers) {
        if (!resolver)
            continue;

        const quint8 proxyId = resolver->proxy().id;
        const int index = ProxyServer::indexById(proxies, proxyId);

        if (index < 0 || (m_proxyDnsMask & ProxyServer::idBit(proxyId)) == 0) {
            resolver.reset(); // its queries are retried by the DNS Client
        } else {
            resolver->setProxy(proxies[index]);
        }
    }
}

void DnsProxyRouter::updateState()
{
    updateMatcher();
    updateError();
}

bool DnsProxyRouter::isOwnQuery(const DnsQuery &query) const
{
    return std::any_of(m_proxyResolvers.cbegin(), m_proxyResolvers.cend(),
            [&](const auto &resolver) { return resolver && resolver->isOwnQuery(query); });
}

void DnsProxyRouter::resolve(const DnsRequest &request)
{
    // The queries don't wait for the failed events
    if (m_error == ErrorNoEvents) {
        retryQueryEvents();
        emit routedDirectly(request);
        return;
    }

    const quint64 queryId = ++m_lastQueryId;

    m_requests.insert(queryId, request);

    m_matcher->addQuery(
            queryId, request.query.name(), request.query.type(), DnsEtwListener::currentTimeUs());
}

void DnsProxyRouter::addQueryEvent(const DnsQueryEvent &event)
{
    if (m_matcher) {
        m_matcher->addEvent(event);
    }
}

void DnsProxyRouter::onFlushed()
{
    if (m_matcher) {
        m_matcher->onFlushed(DnsEtwListener::currentTimeUs());
    }
}

bool DnsProxyRouter::canRoute() const
{
    if (!isProxyDnsUsed() || m_servers.isEmpty())
        return false;

    // Windows 7 has no query events
    return m_funcs.isEventsOpened();
}

DnsProxyRouter::Error DnsProxyRouter::routeError() const
{
    if (!isProxyDnsUsed())
        return ErrorNone;

    if (m_servers.isEmpty())
        return ErrorNoServers;

    return isEventsReceived() ? ErrorNone : ErrorNoEvents;
}

// The listener's session stopped by another process is lost till reopened
bool DnsProxyRouter::isEventsReceived() const
{
    if (!isEnabled() || m_queryEventsFailed)
        return false;

    return !m_funcs.isSessionLost();
}

void DnsProxyRouter::updateError()
{
    const Error error = routeError();
    if (m_error == error)
        return;

    m_error = error;

    // The waiting queries don't wait for the failed events
    if (error == ErrorNoEvents) {
        routeRequestsDirectly();
    }

    emit errorChanged();
}

// By the next query: the reopened session takes the query events enabled
void DnsProxyRouter::retryQueryEvents()
{
    if (!m_queryEventsFailed || m_funcs.isSessionLost())
        return;

    m_queryEventsFailed = !m_funcs.setQueryEventsEnabled(true);

    updateError();
}

void DnsProxyRouter::updateMatcher()
{
    const bool enable = canRoute();

    if (isEnabled() == enable)
        return;

    if (enable) {
        openMatcher();
    } else {
        closeMatcher();
    }
}

// A query without its events goes directly by the matcher's timeout
void DnsProxyRouter::openMatcher()
{
    m_queryEventsFailed = !m_funcs.setQueryEventsEnabled(true);

    m_matcher = std::make_unique<DnsQueryProcessMatcher>();

    auto matcher = m_matcher.get();

    matcher->setIsProxied(
            [this](quint32 pid, const QString &name) { return queryProxyId(pid, name) != 0; });

    connect(matcher, &DnsQueryProcessMatcher::flushRequested, this,
            &DnsProxyRouter::flushRequested);
    connect(matcher, &DnsQueryProcessMatcher::queryMatched, this, &DnsProxyRouter::onQueryMatched);
}

// The events of all queries cost while enabled
void DnsProxyRouter::closeMatcher()
{
    m_funcs.setQueryEventsEnabled(false);
    m_queryEventsFailed = false;

    m_matcher.reset();

    routeRequestsDirectly();
}

void DnsProxyRouter::routeRequestsDirectly()
{
    const QList<DnsRequest> requests = m_requests.values();
    m_requests.clear();

    for (const DnsRequest &request : requests) {
        emit routedDirectly(request);
    }
}

// Null when the Proxy is removed since the driver's conf
DnsProxyResolver *DnsProxyRouter::proxyResolver(quint8 proxyId)
{
    std::unique_ptr<DnsProxyResolver> &resolver = m_proxyResolvers[proxyId - 1];
    if (resolver) {
        return resolver.get();
    }

    const QList<ProxyServer> proxies = m_funcs.proxies();

    const int index = ProxyServer::indexById(proxies, proxyId);
    if (index < 0)
        return nullptr;

    resolver = std::make_unique<DnsProxyResolver>();
    resolver->setProxy(proxies[index]);
    resolver->setServers(m_servers);

    connect(resolver.get(), &DnsResolver::resolved, this, &DnsProxyRouter::resolved);

    return resolver.get();
}

void DnsProxyRouter::onQueryMatched(quint64 queryId, quint32 pid)
{
    const auto it = m_requests.constFind(queryId);
    if (it == m_requests.cend())
        return;

    const DnsRequest request = it.value();
    m_requests.erase(it);

    const quint8 proxyId = queryProxyId(pid, request.query.name());
    if (proxyId == 0) {
        emit routedDirectly(request);
        return;
    }

    DnsProxyResolver *resolver = proxyResolver(proxyId);
    if (!resolver) {
        refuseQuery(request);
        return;
    }

    resolver->resolve(request);
}

quint8 DnsProxyRouter::queryProxyId(quint32 pid, const QString &name)
{
    if (pid == 0)
        return 0;

    const quint8 proxyId = processProxyId(pid);

    if (!ProxyServer::isIdValid(proxyId) || (m_proxyDnsMask & ProxyServer::idBit(proxyId)) == 0)
        return 0;

    if (isProxyZonesNameSkipped(proxyId, name))
        return 0;

    return proxyId;
}

// The failure doesn't fail all queries: they go directly
quint8 DnsProxyRouter::processProxyId(quint32 pid)
{
    const auto it = m_procProxyIds.constFind(pid);
    if (it != m_procProxyIds.cend()) {
        return it.value();
    }

    const std::optional<quint8> proxyId = m_funcs.procProxyId(pid, m_servers.first());
    if (!proxyId)
        return 0;

    m_procProxyIds.insert(pid, *proxyId);

    return *proxyId;
}

// By the name's Hosts Zones: the address Zones don't take a name
bool DnsProxyRouter::isProxyZonesNameSkipped(quint8 proxyId, const QString &name) const
{
    const FORT_CONF_PROXIES &proxies = m_funcs.proxyMasks();
    const FORT_CONF_RULE_ZONES &zones = proxies.zones[proxyId - 1];

    const quint32 zonesMask = zones.accept_mask | zones.reject_mask;
    const quint32 nameZonesMask = (zonesMask != 0) ? m_hostZonesDb.match(name, zonesMask) : 0;

    return DriverCommon::proxyZonesNameSkipped(proxies, proxyId, nameZonesMask);
}

// The Program's Proxy is removed since the driver's conf
void DnsProxyRouter::refuseQuery(const DnsRequest &request)
{
    DnsAnswer answer;
    answer.setError(request.query, QStringLiteral("No proxy"), ARES_RCODE_REFUSED);

    emit resolved(request, answer);
}
