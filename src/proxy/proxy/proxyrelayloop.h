#ifndef PROXYRELAYLOOP_H
#define PROXYRELAYLOOP_H

#include <QString>
#include <QThread>

#include <list>
#include <unordered_set>

#include "proxyrelayio.h"

#include <mswsock.h>

class ProxyRelay;
class ProxyRelayConn;
class ProxyRelayListener;

// The relay's completion port, processed by one thread
class ProxyRelayLoop
{
public:
    struct HandshakeTimer
    {
        quint64 deadline = 0; // GetTickCount64()'s msec
        ProxyRelayConn *conn = nullptr;
    };

    using HandshakeTimers = std::list<HandshakeTimer>;

    explicit ProxyRelayLoop(ProxyRelay *relay);
    ~ProxyRelayLoop();

    Q_DISABLE_COPY_MOVE(ProxyRelayLoop)

    ProxyRelay *relay() const { return m_relay; }

    const QString &errorString() const { return m_errorString; }

    bool isRunning() const { return m_thread != nullptr; }

    int handshakeTimeout() const { return m_handshakeTimeout; }
    void setHandshakeTimeout(int msec) { m_handshakeTimeout = msec; }

    LPFN_ACCEPTEX acceptEx() const { return m_acceptEx; }
    LPFN_CONNECTEX connectEx() const { return m_connectEx; }

    bool listen(bool isIPv6, quint16 port);
    quint16 listenPort(bool isIPv6) const;

    bool start();
    void stop();

    bool associate(SOCKET socket);

    // Takes the accepted socket
    void addConn(SOCKET client);

    HandshakeTimers::iterator startHandshakeTimer(ProxyRelayConn *conn);
    void stopHandshakeTimer(HandshakeTimers::iterator timer);

    // Of the listeners' accepts, which failed to be posted
    void startAcceptRetry();

private:
    bool setupIo();

    bool setupIocp();
    void closeIocp();

    bool loadExtensions();

    bool startListeners();

    void run();
    quint64 nextDeadline() const;
    DWORD waitTimeout() const;
    void processCompletion(OVERLAPPED *overlapped, DWORD bytes, int error);
    void expireHandshakes();
    void retryAccepts();

    void shutdownIos();

    void checkIoDone(ProxyRelayIo *io);
    void deleteIos();

    void setErrorString(const QString &text);

private:
    int m_handshakeTimeout;

    quint64 m_acceptRetryDeadline; // GetTickCount64()'s msec

    HANDLE m_iocp = nullptr;

    LPFN_ACCEPTEX m_acceptEx = nullptr;
    LPFN_CONNECTEX m_connectEx = nullptr;

    ProxyRelay *m_relay = nullptr;

    ProxyRelayListener *m_listeners[2] = {}; // IPv4, IPv6

    std::unique_ptr<QThread> m_thread;

    std::unordered_set<ProxyRelayIo *> m_ios;

    // The connections in their proxy handshake, by their deadline
    HandshakeTimers m_handshakeTimers;

    QString m_errorString;
};

#endif // PROXYRELAYLOOP_H
