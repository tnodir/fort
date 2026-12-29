#include "proxymanager.h"

#include <QHostInfo>
#include <QLoggingCategory>

#include <algorithm>

#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/proxy.h>
#include <fortglobal.h>
#include <util/net/netutil.h>
#include <util/net/tcptable.h>

using namespace Fort;

namespace {

const QLoggingCategory LC("proxy.manager");

inline constexpr int proxyHostRetryMinSecs = 5;
inline constexpr int proxyHostRetryMaxSecs = 5 * 60;
inline constexpr int proxyHostRefreshSecs = 10 * 60;

inline constexpr int relayRestartMinSecs = 1;
inline constexpr int relayRestartMaxSecs = 30;

inline constexpr int proxyStatesUpdateMsecs = 1000;

void appendError(QString &errorMessage, const QString &error)
{
    if (!errorMessage.isEmpty()) {
        errorMessage += '\n';
    }
    errorMessage += error;
}

bool isProcessListening(quint32 processId, const QHostAddress &address, quint16 port)
{
    bool isIPv6 = false;
    const ip_addr_t ip = NetUtil::hostAddressToIp(address, isIPv6);

    return TcpTable::isProcessListening(processId, ip, isIPv6, port);
}

void appendOffListeners(QStringList &list, const char *protocol, quint16 port4, quint16 port6)
{
    QStringList versions;

    if (port4 == 0) {
        versions.append("IPv4");
    }
    if (port6 == 0) {
        versions.append("IPv6");
    }

    if (versions.isEmpty())
        return;

    list.append(QLatin1String(protocol) + ' ' + versions.join(", "));
}

// The same host keeps its lookups' state, another one is looked up at once
ProxyHostLookup proxyHostLookup(const QString &hostName, const ProxyHostLookup &oldHost)
{
    if (oldHost.name != hostName) {
        return { .nextLookup = QDeadlineTimer(0), .name = hostName };
    }

    ProxyHostLookup host = oldHost;

    if (host.lookingUp) {
        // The reload drops its pending lookup's result
        host.lookingUp = false;
        host.nextLookup = QDeadlineTimer(0);
    }

    return host;
}

}

ProxyRelayStatus::State ProxyRelayStatus::state() const
{
    if (listenersCount() == 0) {
        return errorMessage.isEmpty() ? StateStopped : StateError;
    }

    return isListeningAll() ? StateRunning : StateRunningWithErrors;
}

ProxyRelayProxyState ProxyRelayStatus::proxyState(quint8 proxyId) const
{
    for (const ProxyRelayProxyState &state : proxyStates) {
        if (state.proxyId == proxyId)
            return state;
    }

    return {};
}

int ProxyRelayStatus::listenersCount() const
{
    return int(relayPorts.tcp_port4 != 0) + int(relayPorts.tcp_port6 != 0)
            + int(relayPorts.udp_port4 != 0) + int(relayPorts.udp_port6 != 0);
}

bool ProxyRelayStatus::isListeningAll() const
{
    return listenersCount() == 4; // TCP and UDP of IPv4 and IPv6
}

QString ProxyRelayStatus::offListenersText() const
{
    QStringList list;

    appendOffListeners(list, "TCP", relayPorts.tcp_port4, relayPorts.tcp_port6);
    appendOffListeners(list, "UDP", relayPorts.udp_port4, relayPorts.udp_port6);

    return list.join("; ");
}

ProxyManager::ProxyManager(QObject *parent) : QObject(parent)
{
    m_hostsLookupTimer.setSingleShot(true);

    connect(&m_hostsLookupTimer, &QTimer::timeout, this, &ProxyManager::lookupProxyHosts);

    m_relayRestartTimer.setSingleShot(true);

    connect(&m_relayRestartTimer, &QTimer::timeout, this, &ProxyManager::restartRelay);

    m_proxyStatesTimer.setSingleShot(true);

    connect(&m_proxyStatesTimer, &QTimer::timeout, this, [&] {
        if (std::exchange(m_proxyStatesPending, false)) {
            updateProxyStates();
        }
    });
}

FORT_CONF_RELAY_PORTS ProxyManager::relayListenPorts() const
{
    FORT_CONF_RELAY_PORTS ports = {};

    if (m_relay && m_relay->isRunning()) {
        ports.tcp_port4 = m_relay->listenPort(/*isIPv6=*/false, /*isUdp=*/false);
        ports.tcp_port6 = m_relay->listenPort(/*isIPv6=*/true, /*isUdp=*/false);
        ports.udp_port4 = m_relay->listenPort(/*isIPv6=*/false, /*isUdp=*/true);
        ports.udp_port6 = m_relay->listenPort(/*isIPv6=*/true, /*isUdp=*/true);
    }

    return ports;
}

void ProxyManager::setUp()
{
    setupRelay();

    setupConfManagers();

    loadProxies();
}

void ProxyManager::tearDown()
{
    ++m_proxiesGeneration; // drop the pending lookups

    m_hostsLookupTimer.stop();

    stopRelay();

    m_proxyStatesTimer.stop();
}

void ProxyManager::startRelay()
{
    if (m_relayRestartTimer.isActive())
        return; // the failed relay or listeners restart after its delay

    if (m_status.isListeningAll())
        return;

    QString errorMessage;

    if (!listenAndStartRelay(errorMessage)) {
        // The driver's conf being written gets no ports, as by a failure of the running relay
        m_relay->stop();
    }

    updateStatus(errorMessage);

    if (m_status.isListeningAll()) {
        m_relayRestartReset = QDeadlineTimer(relayRestartMaxSecs * 1000);
    } else {
        m_relayRestartReset = QDeadlineTimer(QDeadlineTimer::Forever); // not running or listening
        scheduleRelayRestart();
    }
}

void ProxyManager::stopRelay()
{
    m_relayRestartTimer.stop();
    m_relayRestartSecs = 0;

    m_relay->stop();

    // The UDP refusals are learned again by the next start
    m_relay->clearProxiesErrors();

    updateStatus();
}

void ProxyManager::setStatus(const ProxyRelayStatus &status)
{
    if (m_status == status)
        return;

    const bool isNewError = status.hasNewError(m_status);

    m_status = status;

    emit statusChanged();

    if (isNewError) {
        emit relayErrorOccurred();
    }
}

void ProxyManager::setupRelay()
{
    m_relay = std::make_unique<ProxyRelay>();

    m_relay->setFailedHandler([this] {
        QMetaObject::invokeMethod(this, &ProxyManager::onRelayFailed, Qt::QueuedConnection);
    });

    m_relay->setProcessListeningFunc(&isProcessListening);

    m_relay->setProxyStatesChangedHandler([this] {
        QMetaObject::invokeMethod(this, &ProxyManager::onProxyStatesChanged, Qt::QueuedConnection);
    });
}

bool ProxyManager::listenAndStartRelay(QString &errorMessage)
{
    // A listener's error leaves its IP version's and protocol's proxied connections blocked till
    // its restart
    const int listenCount = int(listenRelay(/*isIPv6=*/false, /*isUdp=*/false, errorMessage))
            + int(listenRelay(/*isIPv6=*/true, /*isUdp=*/false, errorMessage))
            + int(listenRelay(/*isIPv6=*/false, /*isUdp=*/true, errorMessage))
            + int(listenRelay(/*isIPv6=*/true, /*isUdp=*/true, errorMessage));

    if (listenCount == 0)
        return false; // restarted as by the start's error

    if (!m_relay->start()) {
        appendError(errorMessage, "Relay start error: " + m_relay->errorString());
        return false;
    }

    return true;
}

bool ProxyManager::listenRelay(bool isIPv6, bool isUdp, QString &errorMessage)
{
    if (m_relay->listenPort(isIPv6, isUdp) != 0)
        return true; // of the running relay

    if (m_relay->listen(isIPv6, isUdp))
        return true;

    appendError(errorMessage,
            QString("%1 %2 relay error: %3")
                    .arg(isIPv6 ? "IPv6" : "IPv4", isUdp ? "UDP" : "TCP", m_relay->errorString()));

    return false;
}

void ProxyManager::onRelayFailed()
{
    if (!m_relay->isFailed())
        return; // stopped or restarted since

    QString errorMessage;
    appendError(errorMessage, "Relay error: " + m_relay->errorString());

    // The driver's conf gets no ports and blocks its redirected connections till the restart, so
    // no other socket gets them on its freed ports
    m_relay->stop();

    scheduleRelayRestart();

    updateStatus(errorMessage);

    emit relayPortsChanged();
}

void ProxyManager::onProxyStatesChanged()
{
    if (m_proxyStatesTimer.isActive()) {
        m_proxyStatesPending = true;
        return;
    }

    updateProxyStates();
}

// The connections' changes are taken at most once per proxyStatesUpdateMsecs: each status'
// change is sent to the clients
void ProxyManager::updateProxyStates()
{
    ProxyRelayStatus status = m_status;
    status.proxyStates = m_relay->takeProxyStates();

    setStatus(status);

    m_proxyStatesTimer.start(proxyStatesUpdateMsecs);
}

void ProxyManager::scheduleRelayRestart()
{
    if (m_relayRestartReset.hasExpired()) {
        m_relayRestartSecs = 0;
    }

    m_relayRestartSecs =
            std::clamp(m_relayRestartSecs * 2, relayRestartMinSecs, relayRestartMaxSecs);

    m_relayRestartTimer.start(m_relayRestartSecs * 1000);
}

void ProxyManager::restartRelay()
{
    const quint64 oldPorts = relayPorts().v;

    startRelay();

    // Else the driver's conf has them: no ports of the failed relay
    if (relayPorts().v != oldPorts) {
        emit relayPortsChanged();
    }
}

void ProxyManager::updateStatus(const QString &errorMessage)
{
    const ProxyRelayStatus status = {
        .unresolvedMask = unresolvedProxiesMask(),
        .relayPorts = relayListenPorts(),
        .errorMessage = errorMessage,
        .proxyStates = m_relay->takeProxyStates(),
    };

    // The restarts repeat the same errors
    if (status.hasNewError(m_status)) {
        qCWarning(LC).noquote() << errorMessage;
    }

    setStatus(status);
}

void ProxyManager::updateUnresolvedStatus()
{
    ProxyRelayStatus status = m_status;
    status.unresolvedMask = unresolvedProxiesMask();

    setStatus(status);
}

quint32 ProxyManager::unresolvedProxiesMask() const
{
    quint32 mask = 0;

    for (const ProxyServer &proxy : m_proxies) {
        // The failed lookups keep the old addresses
        if (proxy.addresses.isEmpty() && m_proxyHosts.value(proxy.id).retrySecs != 0) {
            mask |= ProxyServer::idBit(proxy.id);
        }
    }

    return mask;
}

void ProxyManager::setupConfManagers()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confProxyManager = Fort::dependency<ConfProxyManager>();

    connect(confManager, &ConfManager::imported, this, &ProxyManager::loadProxies);

    connect(confProxyManager, &ConfProxyManager::proxyAdded, this, &ProxyManager::loadProxies);
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this, &ProxyManager::loadProxies);
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, this, &ProxyManager::onProxyUpdated);
}

void ProxyManager::onProxyUpdated(quint8 proxyId)
{
    // Its UDP refusal may be fixed on the proxy's side: tried again
    m_relay->clearProxyErrors(proxyId);

    loadProxies();
}

void ProxyManager::loadProxies()
{
    ++m_proxiesGeneration;

    const QList<ProxyServer> oldProxies = std::exchange(m_proxies, {});
    const QHash<quint8, ProxyHostLookup> oldHosts = std::exchange(m_proxyHosts, {});

    confProxyManager()->walkProxies([&](const Proxy &proxy) {
        addProxy(proxy, oldProxies, oldHosts);
        return true;
    });

    m_relay->setProxies(m_proxies);

    emit proxiesChanged();

    lookupProxyHosts();

    updateUnresolvedStatus();
}

void ProxyManager::addProxy(const Proxy &proxy, const QList<ProxyServer> &oldProxies,
        const QHash<quint8, ProxyHostLookup> &oldHosts)
{
    ProxyServer server = proxy.toServer();

    if (server.addresses.isEmpty()) {
        const ProxyHostLookup oldHost = oldHosts.value(proxy.proxyId);

        // The same host's addresses serve till its next lookup
        if (oldHost.name == proxy.host) {
            const int oldIndex = ProxyServer::indexById(oldProxies, proxy.proxyId);
            server.addresses = oldProxies.value(oldIndex).addresses;
        }

        m_proxyHosts.insert(proxy.proxyId, proxyHostLookup(proxy.host, oldHost));
    }

    m_proxies.append(server);
}

void ProxyManager::lookupProxyHosts()
{
    for (auto it = m_proxyHosts.begin(); it != m_proxyHosts.end(); ++it) {
        ProxyHostLookup &host = it.value();

        if (!host.lookingUp && host.nextLookup.hasExpired()) {
            lookupProxyHost(it.key(), host);
        }
    }

    scheduleProxyHostsLookup();
}

void ProxyManager::lookupProxyHost(quint8 proxyId, ProxyHostLookup &host)
{
    const quint32 generation = m_proxiesGeneration;

    host.lookingUp = true;

    QHostInfo::lookupHost(host.name, this,
            [=, this](const QHostInfo &info) { onProxyHostLookedUp(generation, proxyId, info); });
}

void ProxyManager::onProxyHostLookedUp(quint32 generation, quint8 proxyId, const QHostInfo &info)
{
    if (generation != m_proxiesGeneration)
        return; // the Proxies are reloaded

    ProxyHostLookup &host = m_proxyHosts[proxyId];
    host.lookingUp = false;

    // The failed lookup keeps the old addresses till its retry
    const bool ok = setProxyAddresses(proxyId, info);

    host.retrySecs =
            ok ? 0 : std::clamp(host.retrySecs * 2, proxyHostRetryMinSecs, proxyHostRetryMaxSecs);
    host.nextLookup = QDeadlineTimer((ok ? proxyHostRefreshSecs : host.retrySecs) * 1000);

    scheduleProxyHostsLookup();

    updateUnresolvedStatus();
}

bool ProxyManager::setProxyAddresses(quint8 proxyId, const QHostInfo &info)
{
    const QList<QHostAddress> addresses = info.addresses();

    if (info.error() != QHostInfo::NoError || addresses.isEmpty()) {
        qCWarning(LC) << "Proxy host lookup error:" << info.hostName() << info.errorString();
        return false;
    }

    const int index = ProxyServer::indexById(m_proxies, proxyId);
    if (index >= 0) {
        m_proxies[index].addresses = addresses;

        m_relay->setProxies(m_proxies);

        emit proxiesChanged();
    }

    return true;
}

void ProxyManager::scheduleProxyHostsLookup()
{
    QDeadlineTimer nextLookup(QDeadlineTimer::Forever);

    for (const ProxyHostLookup &host : std::as_const(m_proxyHosts)) {
        if (!host.lookingUp) {
            nextLookup = qMin(nextLookup, host.nextLookup);
        }
    }

    if (nextLookup.isForever()) {
        m_hostsLookupTimer.stop();
    } else {
        m_hostsLookupTimer.start(int(nextLookup.remainingTime()));
    }
}
