#ifndef PROXYMANAGER_H
#define PROXYMANAGER_H

#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

#include <memory>

#include <common/fortconf.h>

#include <proxy/proxyrelay.h>
#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

class QHostInfo;

class Proxy;

inline bool operator==(const FORT_CONF_RELAY_PORTS &l, const FORT_CONF_RELAY_PORTS &r)
{
    return l.v == r.v;
}

struct ProxyRelayStatus
{
    enum State : qint8 {
        StateStopped = 0,
        StateRunning,
        StateRunningWithErrors, // some listeners failed
        StateError,
        StateCount
    };

    bool operator==(const ProxyRelayStatus &o) const = default;

    bool isHostUnresolved(quint8 proxyId) const
    {
        return ProxyServer::isIdValid(proxyId)
                && (unresolvedMask & ProxyServer::idBit(proxyId)) != 0;
    }

    // Empty when the proxy has no connections nor errors
    ProxyRelayProxyState proxyState(quint8 proxyId) const;

    // Not repeated by the restarts
    bool hasNewError(const ProxyRelayStatus &old) const
    {
        return !errorMessage.isEmpty() && errorMessage != old.errorMessage;
    }

    State state() const;

    // Of the relayPorts
    int listenersCount() const;
    bool isListeningAll() const;

    // Of the relayPorts' zero ones, e.g. "TCP IPv6; UDP IPv4, IPv6"
    QString offListenersText() const;

    quint32 unresolvedMask = 0; // the Proxies without addresses after their hosts' failed lookups

    // Of the listeners: their IP versions' and protocols' connections are relayed
    FORT_CONF_RELAY_PORTS relayPorts = {};

    // Of the last start
    QString errorMessage;

    QList<ProxyRelayProxyState> proxyStates; // of the relay's proxies with connections or errors
};

struct ProxyHostLookup
{
    bool lookingUp = false;
    int retrySecs = 0; // of the failed lookups' retry, 0 after a success

    QDeadlineTimer nextLookup; // the failed lookup's retry or the addresses' refresh

    QString name;
};

// Relays the Programs' connections, redirected by the driver, through their Proxies; resolves the
// Proxies' hosts on their changes, retries the failed lookups and refreshes the addresses
// periodically
class ProxyManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit ProxyManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ProxyManager)

    // Of the relay, set by the service
    const ProxyRelayStatus &status() const { return m_status; }

    // Of the running relay's listeners, for the driver's conf
    FORT_CONF_RELAY_PORTS relayPorts() const { return m_status.relayPorts; }

    // Of the master, with their hosts' addresses: also for the DNS forwarder's tunnels
    const QList<ProxyServer> &proxies() const { return m_proxies; }

    void setUp() override;
    void tearDown() override;

    void startRelay();
    void stopRelay();

signals:
    void statusChanged();

    // Of the status' new error, after its statusChanged()
    void relayErrorOccurred();

    // By the loop's error (zero ports: the driver's conf blocks its connections) or the restart
    // of the failed relay or listeners: for the driver's conf
    void relayPortsChanged();

    // The Proxies are reloaded or a host's addresses are changed
    void proxiesChanged();

protected:
    void setStatus(const ProxyRelayStatus &status);

private:
    // Of the running relay's listeners
    FORT_CONF_RELAY_PORTS relayListenPorts() const;

    void setupRelay();

    bool listenAndStartRelay(QString &errorMessage);
    bool listenRelay(bool isIPv6, bool isUdp, QString &errorMessage);
    void onRelayFailed();
    void onProxyStatesChanged();
    void updateProxyStates();
    void scheduleRelayRestart();
    void restartRelay();
    void updateStatus(const QString &errorMessage = {});
    void updateUnresolvedStatus();
    quint32 unresolvedProxiesMask() const;

    void setupConfManagers();
    void onProxyUpdated(quint8 proxyId);

    void loadProxies();
    void addProxy(const Proxy &proxy, const QList<ProxyServer> &oldProxies,
            const QHash<quint8, ProxyHostLookup> &oldHosts);

    void lookupProxyHosts();
    void lookupProxyHost(quint8 proxyId, ProxyHostLookup &host);
    void onProxyHostLookedUp(quint32 generation, quint8 proxyId, const QHostInfo &info);
    bool setProxyAddresses(quint8 proxyId, const QHostInfo &info);
    void scheduleProxyHostsLookup();

private:
    bool m_proxyStatesPending = false; // changed while m_proxyStatesTimer is active

    quint32 m_proxiesGeneration = 0; // of the loaded Proxies, to drop the stale lookups

    QList<ProxyServer> m_proxies;

    QHash<quint8, ProxyHostLookup> m_proxyHosts; // the m_proxies' host names to look up, by id

    QTimer m_hostsLookupTimer; // of the m_proxyHosts' next lookup

    int m_relayRestartSecs = 0; // of the failed relay or listeners, doubled by repeated failures

    // Of the relay listening on all: its failure after restarts it soon
    QDeadlineTimer m_relayRestartReset;

    QTimer m_relayRestartTimer; // of the failed relay or listeners

    QTimer m_proxyStatesTimer; // limits the status' updates by the proxies' states

    ProxyRelayStatus m_status;

    std::unique_ptr<ProxyRelay> m_relay; // of the master only
};

#endif // PROXYMANAGER_H
