#include "proxycheck.h"

#include "httpconnecthandshake.h"
#include "socks5handshake.h"

namespace {

inline constexpr int checkTimeoutMsec = 30 * 1000;

// Of the HTTP proxy's CONNECT
ProxyTarget httpCheckTarget()
{
    ProxyTarget target;
    target.hostName = "example.com";
    target.port = 443;
    return target;
}

// The SOCKS5 proxy's UDP association when checkUdp
std::unique_ptr<ProxyHandshake> createHandshake(const ProxyServer &proxy, bool checkUdp)
{
    if (proxy.type == ProxyTypeHttp) {
        return std::make_unique<HttpConnectHandshake>(proxy, httpCheckTarget());
    }

    if (checkUdp) {
        return Socks5Handshake::createUdpAssociate(proxy);
    }

    return std::make_unique<Socks5Handshake>(proxy, ProxyTarget(), Socks5Handshake::CommandNone);
}
}

ProxyCheck::ProxyCheck(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);

    connect(&m_timer, &QTimer::timeout, this, [&] { fail("Proxy handshake timeout"); });

    connect(&m_socket, &QTcpSocket::connected, this, &ProxyCheck::sendOutput);
    connect(&m_socket, &QTcpSocket::readyRead, this, &ProxyCheck::onReadyRead);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &ProxyCheck::onSocketError);
}

void ProxyCheck::start(const ProxyServer &proxy, bool checkUdp)
{
    stop();

    m_udpRefused = false;
    m_errorMessage.clear();

    m_handshake = createHandshake(proxy, checkUdp);
    m_handshake->start();

    // Of the fields
    if (m_handshake->isFailed()) {
        fail(m_handshake->errorString());
        return;
    }

    m_timer.start(checkTimeoutMsec);

    m_socket.connectToHost(proxy.host, proxy.port);
}

void ProxyCheck::stop()
{
    m_timer.stop();
    m_socket.abort();
    m_handshake.reset();
}

void ProxyCheck::onReadyRead()
{
    if (!isChecking())
        return;

    const QByteArray data = m_socket.readAll();
    m_handshake->processInput(data.constData(), int(data.size()));

    if (m_handshake->isFailed()) {
        handshakeFailed();
        return;
    }

    if (m_handshake->isDone()) {
        finish(/*ok=*/true);
        return;
    }

    sendOutput();
}

void ProxyCheck::onSocketError(QAbstractSocket::SocketError socketError)
{
    if (!isChecking())
        return;

    if (socketError == QAbstractSocket::RemoteHostClosedError) {
        fail("Proxy closed the connection");
        return;
    }

    fail("Proxy connection error: " + m_socket.errorString());
}

void ProxyCheck::sendOutput()
{
    const QByteArray output = m_handshake->takeOutput();
    if (output.isEmpty())
        return;

    m_socket.write(output);
}

void ProxyCheck::handshakeFailed()
{
    m_udpRefused = m_handshake->isUdpRefused();

    fail(m_handshake->errorString());
}

void ProxyCheck::fail(const QString &errorMessage)
{
    m_errorMessage = errorMessage;

    finish(/*ok=*/false);
}

void ProxyCheck::finish(bool ok)
{
    stop();

    emit finished(ok);
}
