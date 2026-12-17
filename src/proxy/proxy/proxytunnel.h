#ifndef PROXYTUNNEL_H
#define PROXYTUNNEL_H

#include <QElapsedTimer>
#include <QObject>
#include <QTcpSocket>

#include <memory>

#include "proxyhandshake.h"

// A TCP connection to the target through the proxy: the proxy's handshake, then the target's data
class ProxyTunnel : public QObject
{
    Q_OBJECT

public:
    explicit ProxyTunnel(QObject *parent = nullptr);

    bool isStarted() const { return m_handshake != nullptr; }
    bool isOpen() const { return isActive() && m_handshake->isDone(); }

    // Of the started tunnel
    const ProxyHandshake *handshake() const { return m_handshake.get(); }

    // From the proxy's connecting (without the host's lookup) till the open
    qint64 latencyMsec() const { return m_latencyMsec; }

    // The failure is the target's: the proxy failed to connect to it, or the open tunnel failed
    bool isTargetError() const { return m_targetError; }

    // Of the failure
    const QString &errorMessage() const { return m_errorMessage; }

    // Connects to the proxy's addresses in turn, by its host without them. Returns false when the
    // handshake fails by the fields, without the failed() signal
    bool start(const ProxyServer &proxy, std::unique_ptr<ProxyHandshake> handshake);
    void stop();

    // Fails the opening tunnel: the proxy's or the awaited target's timeout
    void timeout();

    // The target's data
    QByteArray readAll() { return std::exchange(m_input, {}); }

    // Sent after the open
    void write(const QByteArray &data);

signals:
    void opened();
    void readyRead();

    // Before or after the open: the started tunnel stays failed till its stop
    void failed();

private:
    // Started and not failed
    bool isActive() const { return isStarted() && !m_failed; }

    void connectToProxy();
    void connectToNextAddress();

    void onConnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError socketError);

    void sendOutput();

    void processHandshake(const QByteArray &data);
    void handshakeDone(const QByteArray &data, int consumed);
    void handshakeFailed();

    void setFailed(const QString &errorMessage, bool targetError);
    void fail(const QString &errorMessage, bool targetError);

private:
    bool m_connected = false; // to the proxy
    bool m_failed = false;
    bool m_targetError = false;

    int m_addressIndex = 0; // of the proxy's address to connect to next

    qint64 m_latencyMsec = 0;

    std::unique_ptr<ProxyHandshake> m_handshake;

    QString m_errorMessage;

    QByteArray m_input; // the target's data
    QByteArray m_output; // written before the open

    ProxyServer m_proxy;

    QElapsedTimer m_connectTimer;
    QTcpSocket m_socket;
};

#endif // PROXYTUNNEL_H
