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

    // Of the failed loop, else of the last failed call
    const QString &errorString() const { return m_failed ? m_failedErrorString : m_errorString; }

    bool isRunning() const { return m_thread != nullptr; }

    // The running loop has stopped on its completion port's error or the listeners' failed post
    // retries: till stop()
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

    // Also of the running loop, which adds the listener in its thread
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
    void addListener(int index, ProxyRelayListener *listener);
    bool postListener(int index, ProxyRelayListener *listener);

    bool startListeners();

    void run();
    QString processCompletions();
    quint64 nextDeadline() const;
    DWORD waitTimeout() const;
    void processCompletion(OVERLAPPED *overlapped, DWORD bytes, int error);
    void processProxiesChanged();
    void processListenerAdded(int index);
    void expireTimers();
    bool retryPosts();

    void stopThread();

    void shutdownIos();

    void abandonIos();
    void deleteAddedListeners();

    void setErrorString(const QString &text);

private:
    std::atomic<bool> m_failed = false;

    quint8 m_postRetryCount = 0; // of the consecutive failed retries

    int m_handshakeTimeout;
    int m_udpAssocsMaxCount;

    quint16 m_listenPorts[4] = {}; // of the m_listeners, read by the other threads

    quint64 m_postRetryDeadline; // GetTickCount64()'s msec

    HANDLE m_iocp = nullptr;

    LPFN_ACCEPTEX m_acceptEx = nullptr;
    LPFN_CONNECTEX m_connectEx = nullptr;
    LPFN_WSARECVMSG m_wsaRecvMsg = nullptr;

    ProxyRelay *m_relay = nullptr;

    ProxyRelayListener *m_listeners[4] = {}; // TCP IPv4, IPv6, UDP IPv4, IPv6

    ProxyRelayListener *m_addedListeners[4] = {}; // posted to the running loop by listen()

    std::unique_ptr<QThread> m_thread;

    std::unordered_set<ProxyRelayIo *> m_ios;

    Timers m_timers;

    QByteArray m_relayBuffer;

    QString m_errorString; // of the calls' failures

    QString m_failedErrorString; // of the loop's thread, read when m_failed is set
};

#endif // PROXYRELAYLOOP_H
