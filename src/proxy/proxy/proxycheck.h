#ifndef PROXYCHECK_H
#define PROXYCHECK_H

#include <QElapsedTimer>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include <memory>

#include "proxyhandshake.h"

// Checks the proxy by connections of its own: the CONNECT to example.com:443 through it, then the
// SOCKS5 proxy's UDP association when checking UDP
class ProxyCheck : public QObject
{
    Q_OBJECT

public:
    explicit ProxyCheck(QObject *parent = nullptr);

    bool isChecking() const { return m_handshake != nullptr; }

    // The CONNECT to the target was done: its latency is measured, a failure was of the UDP
    // association
    bool isTargetConnected() const { return m_targetConnected; }

    // The SOCKS5 proxy refused the UDP association
    bool isUdpRefused() const { return m_udpRefused; }

    // Of the connected target: from the proxy's connecting till the tunnel to the target
    qint64 latencyMsec() const { return m_latencyMsec; }

    // Of the failed check
    const QString &errorMessage() const { return m_errorMessage; }

    // Of each connection
    void setTimeout(int msec) { m_timeoutMsec = msec; }

    // The SOCKS5 proxy's UDP association is requested after the CONNECT when checkUdp
    void start(const ProxyServer &proxy, bool checkUdp);
    void stop();

signals:
    void finished(bool ok);

private:
    void startHandshake(std::unique_ptr<ProxyHandshake> handshake);

    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError socketError);

    void sendOutput();

    void handshakeDone();
    void handshakeFailed();
    void timedOut();

    void fail(const QString &errorMessage);
    void finish(bool ok);

private:
    bool m_targetConnected = false;
    bool m_udpRefused = false;
    bool m_checkUdp = false; // the UDP association is to request after the CONNECT
    bool m_udpAssociating = false;

    int m_timeoutMsec;

    qint64 m_latencyMsec = 0;

    std::unique_ptr<ProxyHandshake> m_handshake; // while checking

    QString m_errorMessage;

    ProxyServer m_proxy;

    QElapsedTimer m_connectTimer;
    QTcpSocket m_socket;
    QTimer m_timer;
};

#endif // PROXYCHECK_H
