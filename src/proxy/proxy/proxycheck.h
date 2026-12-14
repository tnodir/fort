#ifndef PROXYCHECK_H
#define PROXYCHECK_H

#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include <memory>

#include "proxyhandshake.h"

// Checks the proxy by a connection of its own: the SOCKS5 greeting and authentication or UDP
// association, the HTTP proxy's CONNECT to example.com:443
class ProxyCheck : public QObject
{
    Q_OBJECT

public:
    explicit ProxyCheck(QObject *parent = nullptr);

    bool isChecking() const { return m_handshake != nullptr; }

    // The SOCKS5 proxy refused the UDP association
    bool isUdpRefused() const { return m_udpRefused; }

    // Of the failed check
    const QString &errorMessage() const { return m_errorMessage; }

    // The SOCKS5 proxy's UDP association is requested when checkUdp
    void start(const ProxyServer &proxy, bool checkUdp);
    void stop();

signals:
    void finished(bool ok);

private:
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError socketError);

    void sendOutput();

    void handshakeFailed();
    void fail(const QString &errorMessage);
    void finish(bool ok);

private:
    bool m_udpRefused = false;

    QString m_errorMessage;

    std::unique_ptr<ProxyHandshake> m_handshake; // while checking

    QTcpSocket m_socket;
    QTimer m_timer;
};

#endif // PROXYCHECK_H
