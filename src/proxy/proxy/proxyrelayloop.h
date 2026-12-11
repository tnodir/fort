#ifndef PROXYRELAYLOOP_H
#define PROXYRELAYLOOP_H

#include <QString>
#include <QThread>

#include <atomic>
#include <map>
#include <unordered_set>

#include "proxyrelayio.h"

#include <mswsock.h>

class ProxyRelay;
class ProxyRelayListener;
class ProxyRelayProxyConn;

// The relay's completion port, processed by one thread
class ProxyRelayLoop
{
public:
    // By the deadline: GetTickCount64()'s msec
    using Timers = std::multimap<quint64, ProxyRelayProxyConn *>;

    explicit ProxyRelayLoop(ProxyRelay *relay);
    ~ProxyRelayLoop();

    Q_DISABLE_COPY_MOVE(ProxyRelayLoop)

    ProxyRelay *relay() const { return m_relay; }

    const QString &errorString() const { return m_errorString; }

    bool isRunning() const { return m_thread != nullptr; }

    // The running loop has stopped on its completion port's error
    bool isFailed() const { return m_failed; }

    int handshakeTimeout() const { return m_handshakeTimeout; }
    void setHandshakeTimeout(int msec) { m_handshakeTimeout = msec; }

    int udpAssocsMaxCount() const { return m_udpAssocsMaxCount; }
    void setUdpAssocsMaxCount(int count) { m_udpAssocsMaxCount = count; }

    LPFN_ACCEPTEX acceptEx() const { return m_acceptEx; }
    LPFN_CONNECTEX connectEx() const { return m_connectEx; }
    LPFN_WSARECVMSG wsaRecvMsg() const { return m_wsaRecvMsg; }

    // Of the pipes' and the datagrams' receives in turn: each sends the received data at once
    QByteArray &relayBuffer() { return m_relayBuffer; }
    const char *relayData() const { return m_relayBuffer.constData(); }

    // Receives into the relay buffer: recv()'s result
    int recvRelay(SOCKET socket, int maxSize = INT_MAX);

    bool listen(bool isIPv6, bool isUdp, quint16 port);
    quint16 listenPort(bool isIPv6, bool isUdp) const;

    bool start();
    void stop();

    // Of the relay's proxies, from any thread
    void postProxiesChanged();

    bool associate(SOCKET socket);

    // Takes the object: deleted when done
    void addIo(ProxyRelayIo *io);

    // Takes the accepted socket
    void addConn(SOCKET client);

    // Deletes the done object
    void checkIoDone(ProxyRelayIo *io);

    Timers::iterator startTimer(ProxyRelayProxyConn *conn, int msec);
    void stopTimer(Timers::iterator timer);

    // Of the listeners' receives, which failed to be posted
    void startPostRetry();

private:
    bool setupIo();

    bool setupIocp();
    void closeIocp();

    bool loadExtensions();

    ProxyRelayListener *createListener(bool isUdp);

    bool startListeners();

    void run();
    int processCompletions();
    quint64 nextDeadline() const;
    DWORD waitTimeout() const;
    void processCompletion(OVERLAPPED *overlapped, DWORD bytes, int error);
    void processProxiesChanged();
    void expireTimers();
    void retryPosts();

    void shutdownIos();

    void deleteIos();
    void clearIos();

    void setErrorString(const QString &text);

private:
    std::atomic<bool> m_failed = false;

    int m_handshakeTimeout;
    int m_udpAssocsMaxCount;

    quint64 m_postRetryDeadline; // GetTickCount64()'s msec

    HANDLE m_iocp = nullptr;

    LPFN_ACCEPTEX m_acceptEx = nullptr;
    LPFN_CONNECTEX m_connectEx = nullptr;
    LPFN_WSARECVMSG m_wsaRecvMsg = nullptr;

    ProxyRelay *m_relay = nullptr;

    ProxyRelayListener *m_listeners[4] = {}; // TCP IPv4, IPv6, UDP IPv4, IPv6

    std::unique_ptr<QThread> m_thread;

    std::unordered_set<ProxyRelayIo *> m_ios;

    Timers m_timers;

    QByteArray m_relayBuffer;

    QString m_errorString;
};

#endif // PROXYRELAYLOOP_H
