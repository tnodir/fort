#include "proxytunnel.h"

#include <QTimer>

ProxyTunnel::ProxyTunnel(QObject *parent) : QObject(parent)
{
    // Without the host's lookup
    connect(&m_socket, &QTcpSocket::hostFound, this, [&] { m_connectTimer.start(); });
    connect(&m_socket, &QTcpSocket::connected, this, &ProxyTunnel::onConnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &ProxyTunnel::onReadyRead);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &ProxyTunnel::onSocketError);
}

bool ProxyTunnel::start(const ProxyServer &proxy, std::unique_ptr<ProxyHandshake> handshake)
{
    stop();

    m_latencyMsec = 0;
    m_errorMessage.clear();

    m_proxy = proxy;

    m_handshake = std::move(handshake);
    m_handshake->start();

    // Of the fields
    if (m_handshake->isFailed()) {
        setFailed(m_handshake->errorString(), /*targetError=*/false);
        return false;
    }

    connectToProxy();

    return true;
}

void ProxyTunnel::stop()
{
    m_socket.abort();
    m_handshake.reset();

    m_failed = false;
    m_targetError = false;
    m_connected = false;
    m_addressIndex = 0;

    m_input.clear();
    m_output.clear();
}

void ProxyTunnel::timeout()
{
    if (!isActive() || isOpen())
        return;

    if (m_handshake->isTargetAwaited()) {
        fail(ProxyHandshake::targetErrorString(ProxyHandshake::targetTimeoutString()),
                /*targetError=*/true);
        return;
    }

    fail(ProxyHandshake::proxyTimeoutString(m_connected), /*targetError=*/false);
}

void ProxyTunnel::write(const QByteArray &data)
{
    if (isOpen()) {
        m_socket.write(data);
    } else {
        m_output.append(data);
    }
}

void ProxyTunnel::connectToProxy()
{
    const QList<QHostAddress> &addresses = m_proxy.addresses;

    if (addresses.isEmpty()) {
        m_socket.connectToHost(m_proxy.host, m_proxy.port);
        return;
    }

    m_socket.connectToHost(addresses.at(m_addressIndex++), m_proxy.port);
}

void ProxyTunnel::connectToNextAddress()
{
    // Not stopped or restarted meanwhile
    if (!isActive() || m_socket.state() != QAbstractSocket::UnconnectedState)
        return;

    connectToProxy();
}

void ProxyTunnel::onConnected()
{
    m_connected = true;

    // The pipelined requests aren't delayed till the previous ones' acknowledgement
    m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);

    sendOutput();
}

void ProxyTunnel::onReadyRead()
{
    if (!isActive())
        return;

    const QByteArray data = m_socket.readAll();

    if (isOpen()) {
        m_input.append(data);
        emit readyRead();
        return;
    }

    processHandshake(data);
}

void ProxyTunnel::onSocketError(QAbstractSocket::SocketError socketError)
{
    if (!isActive())
        return;

    // The socket isn't ready for a reconnect in its signal's handler
    if (!m_connected && m_addressIndex < m_proxy.addresses.size()) {
        QTimer::singleShot(0, this, &ProxyTunnel::connectToNextAddress);
        return;
    }

    const bool targetError = isOpen();

    if (socketError == QAbstractSocket::RemoteHostClosedError) {
        fail("Proxy closed the connection", targetError);
        return;
    }

    fail("Proxy connection error: " + m_socket.errorString(), targetError);
}

void ProxyTunnel::sendOutput()
{
    const QByteArray output = m_handshake->takeOutput();
    if (output.isEmpty())
        return;

    m_socket.write(output);
}

void ProxyTunnel::processHandshake(const QByteArray &data)
{
    const int consumed = m_handshake->processInput(data.constData(), int(data.size()));

    if (m_handshake->isFailed()) {
        handshakeFailed();
        return;
    }

    if (m_handshake->isDone()) {
        handshakeDone(data, consumed);
        return;
    }

    sendOutput();
}

void ProxyTunnel::handshakeDone(const QByteArray &data, int consumed)
{
    m_latencyMsec = m_connectTimer.elapsed();

    m_input = data.mid(consumed);

    m_socket.write(std::exchange(m_output, {}));

    emit opened();

    // Not stopped or restarted by the handler
    if (isOpen() && !m_input.isEmpty()) {
        emit readyRead();
    }
}

void ProxyTunnel::handshakeFailed()
{
    const QString &errorString = m_handshake->errorString();
    const bool targetError = m_handshake->isTargetFailed();

    fail(targetError ? ProxyHandshake::targetErrorString(errorString) : errorString, targetError);
}

void ProxyTunnel::setFailed(const QString &errorMessage, bool targetError)
{
    m_failed = true;
    m_targetError = targetError;
    m_errorMessage = errorMessage;
}

void ProxyTunnel::fail(const QString &errorMessage, bool targetError)
{
    setFailed(errorMessage, targetError);

    m_socket.abort();

    emit failed();
}
