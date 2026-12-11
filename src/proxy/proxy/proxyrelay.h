#ifndef PROXYRELAY_H
#define PROXYRELAY_H

#include <QList>
#include <QMutex>
#include <QString>

#include <functional>
#include <memory>

#include "proxyredirect.h"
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
    bool listenTcp(bool isIPv6, quint16 port = 0);
    quint16 tcpListenPort(bool isIPv6) const;

    bool listenUdp(bool isIPv6, quint16 port = 0);
    quint16 udpListenPort(bool isIPv6) const;

    // Before start(): from the first connect to the proxy till its handshake's end
    void setHandshakeTimeout(int msec);

    // Before start(): of each UDP listener, over it the least recently active one is closed
    void setUdpAssocsMaxCount(int count);

    // Before start(): called from the relay's thread, when it has failed
    void setFailedHandler(const std::function<void()> &handler) { m_failedHandler = handler; }

    bool start();
    void stop();

    // Closes the connections of the removed proxies and of the ones with another server,
    // forgets the refused UDP associations
    void setProxies(const QList<ProxyServer> &proxies);
    bool proxyById(quint8 id, ProxyServer &proxy) const;

    // Called from the relay's thread
    void loopFailed() const;

    virtual qintptr createAcceptSocket(int family) const;
    virtual bool queryRedirect(qintptr socket, ProxyRedirect &redirect) const;

    // Of the received datagram's control data: without the records
    virtual bool datagramRedirect(
            const char *control, int controlSize, ProxyRedirect &redirect) const;
    static QByteArray datagramRecords(const char *control, int controlSize);

private:
    // Returns whether a proxy was added, removed or got another server
    bool replaceProxies(const QList<ProxyServer> &proxies);

private:
    mutable QMutex m_proxiesMutex;

    QList<ProxyServer> m_proxies;

    std::function<void()> m_failedHandler;

    std::unique_ptr<ProxyRelayLoop> m_loop;
};

#endif // PROXYRELAY_H
