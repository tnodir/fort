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

    // Of the running relay's listeners, for the driver's conf
    FORT_CONF_RELAY_PORTS relayPorts() const { return relayListenPorts(); }

    void setUp() override;
    void tearDown() override;

    void startRelay();
    void stopRelay();

private:
    // Of the running relay's listeners
    FORT_CONF_RELAY_PORTS relayListenPorts() const;

    void setupRelay();

    bool listenAndStartRelay(QString &errorMessage);
    bool listenRelay(bool isIPv6, QString &errorMessage);

    void setupConfManagers();

    void loadProxies();
    void addProxy(const Proxy &proxy, const QList<ProxyServer> &oldProxies,
            const QHash<quint8, ProxyHostLookup> &oldHosts);

    void lookupProxyHosts();
    void lookupProxyHost(quint8 proxyId, ProxyHostLookup &host);
    void onProxyHostLookedUp(quint32 generation, quint8 proxyId, const QHostInfo &info);
    bool setProxyAddresses(quint8 proxyId, const QHostInfo &info);
    void scheduleProxyHostsLookup();

private:
    quint32 m_proxiesGeneration = 0; // of the loaded Proxies, to drop the stale lookups

    QList<ProxyServer> m_proxies;

    QHash<quint8, ProxyHostLookup> m_proxyHosts; // the m_proxies' host names to look up, by id

    QTimer m_hostsLookupTimer; // of the m_proxyHosts' next lookup

    std::unique_ptr<ProxyRelay> m_relay; // of the master only
};

#endif // PROXYMANAGER_H
