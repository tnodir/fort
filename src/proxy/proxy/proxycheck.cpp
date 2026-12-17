#include "proxycheck.h"

#include "socks5handshake.h"

namespace {

inline constexpr int defaultTimeoutMsec = 30 * 1000;

ProxyTarget checkTarget()
{
    ProxyTarget target;
    target.hostName = "example.com";
    target.port = 443;
    return target;
}
}

ProxyCheck::ProxyCheck(QObject *parent) : QObject(parent), m_timeoutMsec(defaultTimeoutMsec)
{
    m_timer.setSingleShot(true);

    connect(&m_timer, &QTimer::timeout, this, &ProxyCheck::timedOut);

    // Without the host's lookup
    connect(&m_socket, &QTcpSocket::hostFound, this, [&] { m_connectTimer.start(); });
    connect(&m_socket, &QTcpSocket::connected, this, &ProxyCheck::sendOutput);
    connect(&m_socket, &QTcpSocket::readyRead, this, &ProxyCheck::onReadyRead);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &ProxyCheck::onSocketError);
}

void ProxyCheck::start(const ProxyServer &proxy, bool checkUdp)
{
    m_targetConnected = false;
    m_udpRefused = false;
    m_checkUdp = checkUdp && proxy.type == ProxyTypeSocks5;
    m_udpAssociating = false;
    m_latencyMsec = 0;
    m_errorMessage.clear();

    m_proxy = proxy;

    startHandshake(ProxyHandshake::create(proxy, checkTarget()));
}

void ProxyCheck::stop()
{
    m_timer.stop();
    m_socket.abort();
    m_handshake.reset();
}

void ProxyCheck::startHandshake(std::unique_ptr<ProxyHandshake> handshake)
{
    m_socket.abort();

    m_handshake = std::move(handshake);
    m_handshake->start();

    // Of the fields
    if (m_handshake->isFailed()) {
        fail(m_handshake->errorString());
        return;
    }

    m_timer.start(m_timeoutMsec);

    m_socket.connectToHost(m_proxy.host, m_proxy.port);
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
        handshakeDone();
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

void ProxyCheck::handshakeDone()
{
    if (m_udpAssociating) {
        finish(/*ok=*/true);
        return;
    }

    m_targetConnected = true;
    m_latencyMsec = m_connectTimer.elapsed();

    if (!m_checkUdp) {
        finish(/*ok=*/true);
        return;
    }

    m_udpAssociating = true;

    startHandshake(Socks5Handshake::createUdpAssociate(m_proxy));
}

void ProxyCheck::handshakeFailed()
{
    m_udpRefused = m_handshake->isUdpRefused();

    const QString &errorString = m_handshake->errorString();

    fail(m_handshake->isTargetFailed() ? ProxyHandshake::targetErrorString(errorString)
                                       : errorString);
}

void ProxyCheck::timedOut()
{
    if (m_handshake->isTargetAwaited()) {
        fail(ProxyHandshake::targetErrorString(ProxyHandshake::targetTimeoutString()));
        return;
    }

    fail(ProxyHandshake::proxyTimeoutString(
            /*connected=*/m_socket.state() == QAbstractSocket::ConnectedState));
}

void ProxyCheck::fail(const QString &errorMessage)
{
    m_errorMessage = m_udpAssociating ? "UDP association: " + errorMessage : errorMessage;

    finish(/*ok=*/false);
}

void ProxyCheck::finish(bool ok)
{
    stop();

    emit finished(ok);
}
