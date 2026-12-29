#ifndef PROXYRELAY_H
#define PROXYRELAY_H

#include <QList>
#include <QMutex>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

#include <common/fortconf.h>

#include "proxyredirect.h"
#include "proxyrelayproxystate.h"
#include "proxyserver.h"

class ProxyRelayLoop;

// Relays the connections, redirected by the driver, through their proxies
class ProxyRelay
{
public:
    explicit ProxyRelay();
    virtual ~ProxyRelay();

    Q_DISABLE_COPY_MOVE(ProxyRelay)

    bool isRunning() const;

    // The running relay has stopped on its error: stop() it
    bool isFailed() const;

    QString errorString() const;

    // Listens on the loopback address, port 0 for any free one: before each start() or of the
    // running relay
    bool listen(bool isIPv6, bool isUdp, quint16 port = 0);
    quint16 listenPort(bool isIPv6, bool isUdp) const;

    // Before start(): from the first connect to the proxy till its handshake's end
    void setHandshakeTimeout(int msec);

    // Before start(): of each UDP listener, over it the least recently active one is closed
    void setUdpAssocsMaxCount(int count);

    // Before start(): called from the relay's thread, when it has failed
    void setFailedHandler(const std::function<void()> &handler) { m_failedHandler = handler; }

    // Before start(): called from any thread, when a proxy's state has changed after the last
    // takeProxyStates()
    void setProxyStatesChangedHandler(const std::function<void()> &handler)
    {
        m_proxyStatesChangedHandler = handler;
    }

    // Before start(): called from the relay's thread, whether the process listens on the address of
    // this computer. Without it the proxy's own relayed connections aren't detected
    using ProcessListeningFunc =
            std::function<bool(quint32 processId, const QHostAddress &address, quint16 port)>;
    void setProcessListeningFunc(const ProcessListeningFunc &func)
    {
        m_processListeningFunc = func;
    }

    bool start();
    void stop();

    // Closes the connections of the removed proxies and of the ones with another server,
    // forgets the refused UDP associations
    void setProxies(const QList<ProxyServer> &proxies);
    bool proxyById(quint8 id, ProxyServer &proxy) const;

    // Of the proxies with connections or errors, by id
    QList<ProxyRelayProxyState> takeProxyStates();

    // Its UDP associations aren't opened till its server's change or clearProxyErrors()
    bool isProxyUdpRefused(quint8 proxyId) const;

    // Of the saved proxy: its UDP associations are tried again; the counts stay
    void clearProxyErrors(quint8 proxyId);
    void clearProxiesErrors();

    // Called from the relay's thread
    void loopFailed() const;
    bool isProcessListening(quint32 processId, const QHostAddress &address, quint16 port) const;
    void proxyTunnelStarted(quint8 proxyId, bool isUdp);
    void proxyTunnelClosed(quint8 proxyId, bool isUdp);
    void proxyConnFailed(quint8 proxyId, const QString &errorMessage);
    // The proxy replied by its protocol: not failed, the error is kept as the last one
    void proxyTargetFailed(quint8 proxyId, const QString &errorMessage);
    void proxyUdpRefused(quint8 proxyId);
    // Its own program's connection: the error is kept, while it repeats
    void proxyLooped(quint8 proxyId, const QString &errorMessage);

    virtual qintptr createAcceptSocket(int family) const;
    virtual bool queryRedirect(qintptr socket, ProxyRedirect &redirect) const;

    // Of the received datagram's control data: without the records
    virtual bool datagramRedirect(
            const char *control, int controlSize, ProxyRedirect &redirect) const;
    static QByteArray datagramRecords(const char *control, int controlSize);

private:
    // Returns whether a proxy was added, removed or got another server
    bool replaceProxies(const QList<ProxyServer> &proxies);

    // The errors and UDP refusals are of the old servers
    void clearChangedProxiesErrors(
            const QList<ProxyServer> &oldProxies, const QList<ProxyServer> &proxies);

    void setProxyError(quint8 proxyId, bool failed, const QString &errorMessage);

    void updateProxyState(
            quint8 proxyId, const std::function<void(ProxyRelayProxyState &state)> &update);

private:
    bool m_proxyStatesChanged = false; // after the last takeProxyStates()

    std::atomic<quint32> m_udpRefusedMask = 0; // of the proxies refusing UDP, by their ids' bits

    mutable QMutex m_proxiesMutex;
    QMutex m_proxyStatesMutex;

    QList<ProxyServer> m_proxies;

    ProxyRelayProxyState m_proxyStates[FORT_CONF_PROXY_MAX]; // by the proxy's id - 1

    ProcessListeningFunc m_processListeningFunc;
    std::function<void()> m_failedHandler;
    std::function<void()> m_proxyStatesChangedHandler;

    std::unique_ptr<ProxyRelayLoop> m_loop;
};

#endif // PROXYRELAY_H
