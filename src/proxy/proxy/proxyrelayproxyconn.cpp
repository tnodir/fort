#include "proxyrelayproxyconn.h"

#include <QLoggingCategory>

#include <mswsock.h>

#include "proxyrelay.h"

namespace {

const QLoggingCategory LC("proxy.relayProxyConn");

QString connectErrorMessage(const ProxyServer &proxy, int error)
{
    if (proxy.addresses.isEmpty())
        return "No proxy addresses";

    return "Proxy connection error: " + qt_error_string(error);
}

}

ProxyRelayProxyConn::ProxyRelayProxyConn(ProxyRelayLoop *loop, int downHeldBufferSize) :
    ProxyRelayIo(loop), m_down(this, OpDownRecv, OpDownSend, downHeldBufferSize)
{
    m_connectOp.type = OpConnect;
    m_handshakeSendOp.type = OpHandshakeSend;
}

ProxyRelayProxyConn::~ProxyRelayProxyConn()
{
    ProxyRelayUtil::closeSocket(m_proxySocket);
}

void ProxyRelayProxyConn::timerExpired()
{
    stopTimer();

    timedOut();
}

void ProxyRelayProxyConn::proxiesChanged()
{
    if (isClosed())
        return;

    ProxyServer proxy;
    if (loop()->relay()->proxyById(m_proxy.id, proxy) && proxy.isSameServer(m_proxy))
        return;

    qCDebug(LC) << "Proxy changed:" << m_proxy.id;

    close();
}

bool ProxyRelayProxyConn::setupProxy(quint8 proxyId, quint32 processId, const QByteArray &records)
{
    if (!loop()->relay()->proxyById(proxyId, m_proxy)) {
        qCWarning(LC) << "Proxy not found:" << proxyId;
        return false;
    }

    m_processId = processId;
    m_records = records;

    return true;
}

void ProxyRelayProxyConn::connectProxy()
{
    // A dropped connect's retransmissions would take the system's timeout per address
    startTimer(loop()->handshakeTimeout());

    connectNext();
}

void ProxyRelayProxyConn::startTimer(int msec)
{
    stopTimer();

    m_timer = loop()->startTimer(this, msec);
    m_timerActive = true;
}

void ProxyRelayProxyConn::stopTimer()
{
    if (!m_timerActive)
        return;

    m_timerActive = false;
    loop()->stopTimer(m_timer);
}

void ProxyRelayProxyConn::timedOut()
{
    if (m_handshake && m_handshake->isTargetAwaited()) {
        targetFailed(ProxyHandshake::targetTimeoutString());
    } else {
        connFailed(ProxyHandshake::proxyTimeoutString(/*connected=*/m_state != StateConnect));
    }

    close();
}

void ProxyRelayProxyConn::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    if (op->type == OpConnect) {
        connectCompleted(error);
        return;
    }

    // The proxy's reset of the handshake
    if (error != 0 && isHandshakeOp(op)) {
        connFailed("Proxy connection error: " + qt_error_string(error));
    }

    if (error != 0 || !processOp(op, bytes)) {
        close();
    }
}

bool ProxyRelayProxyConn::isHandshakeOp(const ProxyRelayOp *op) const
{
    if (isTunnel())
        return false;

    return op->type == OpHandshakeSend || op->type == OpDownRecv;
}

bool ProxyRelayProxyConn::processOp(ProxyRelayOp *op, DWORD bytes)
{
    switch (op->type) {
    case OpHandshakeSend:
        return handshakeSent(bytes);
    case OpDownRecv:
        return downReceived();
    case OpDownSend:
        m_down.sendCompleted(bytes);
        return m_down.pump();
    }

    return false;
}

void ProxyRelayProxyConn::closeProxyConn(bool reset)
{
    stopTimer();
    setClosed();

    if (std::exchange(m_tunnelCounted, false)) {
        loop()->relay()->proxyTunnelClosed(m_proxy.id, isUdpAssoc());
    }

    if (reset) {
        ProxyRelayUtil::resetSocket(m_proxySocket);
    } else {
        ProxyRelayUtil::closeSocket(m_proxySocket);
    }
}

void ProxyRelayProxyConn::connFailed(const QString &errorMessage)
{
    qCWarning(LC).noquote() << "Proxy" << m_proxy.id << "error:" << errorMessage;

    loop()->relay()->proxyConnFailed(m_proxy.id, errorMessage);
}

void ProxyRelayProxyConn::targetFailed(const QString &errorMessage)
{
    qCDebug(LC).noquote() << "Proxy" << m_proxy.id << "target error:" << errorMessage;

    loop()->relay()->proxyTargetFailed(m_proxy.id, ProxyHandshake::targetErrorString(errorMessage));
}

void ProxyRelayProxyConn::connectCompleted(int error)
{
    if (error != 0) {
        m_connectError = error;
        ProxyRelayUtil::closeSocket(m_proxySocket);
        connectNext();
        return;
    }

    if (setsockopt(m_proxySocket, SOL_SOCKET, SO_UPDATE_CONNECT_CONTEXT, nullptr, 0) != 0) {
        qCWarning(LC) << "Connect context error:" << WSAGetLastError();
        close();
        return;
    }

    if (isLooped()) {
        looped();
        close();
        return;
    }

    m_records.clear();

    m_down.setFrom(m_proxySocket);

    if (!(ProxyRelayUtil::setNonBlocking(m_proxySocket) && startHandshake())) {
        close();
    }
}

bool ProxyRelayProxyConn::isLooped() const
{
    const QHostAddress &address = proxyAddress();

    // The proxy is on another computer
    if (!address.isLoopback() && ProxyRelayUtil::localAddress(m_proxySocket) != address)
        return false;

    return loop()->relay()->isProcessListening(m_processId, address, m_proxy.port);
}

void ProxyRelayProxyConn::looped()
{
    const QString errorMessage =
            QString("The proxy's own program (PID %1) is proxied by it: select \"No Proxy\" for it")
                    .arg(m_processId);

    qCWarning(LC).noquote() << "Proxy" << m_proxy.id << "error:" << errorMessage;

    loop()->relay()->proxyLooped(m_proxy.id, errorMessage);
}

bool ProxyRelayProxyConn::handshakeSent(DWORD bytes)
{
    m_handshakeSending = false;
    m_handshakeOutput.remove(0, bytes);

    if (!sendHandshakeOutput())
        return false;

    return m_handshake->isDone() ? tryStartTunnel() : true;
}

bool ProxyRelayProxyConn::downReceived()
{
    m_down.recvCompleted();

    return isTunnel() ? tunnelReceived() : processHandshakeReply();
}

void ProxyRelayProxyConn::connectNext()
{
    while (m_addressIndex < m_proxy.addresses.size()) {
        const QHostAddress &address = m_proxy.addresses.at(m_addressIndex++);

        if (startConnect(address))
            return;

        m_connectError = WSAGetLastError();
        ProxyRelayUtil::closeSocket(m_proxySocket);
    }

    connFailed(connectErrorMessage(m_proxy, m_connectError));

    close();
}

bool ProxyRelayProxyConn::startConnect(const QHostAddress &address)
{
    SOCKADDR_STORAGE sa;
    const int saLen = ProxyRelayUtil::toSockAddr(address, m_proxy.port, sa);
    if (saLen == 0)
        return false;

    m_proxySocket = ProxyRelayUtil::createSocket(sa.ss_family);

    return setupProxySocket(sa.ss_family) && postConnect(sa, saLen);
}

bool ProxyRelayProxyConn::setupProxySocket(int family)
{
    if (m_proxySocket == INVALID_SOCKET)
        return false;

    // Exempts the connection from the redirection
    if (!m_records.isEmpty() && !ProxyRelayUtil::setRedirectRecords(m_proxySocket, m_records))
        return false;

    // Else the ports in TIME_WAIT limit the connections to all the proxies; fails in Windows 7
    ProxyRelayUtil::setReuseUnicastPort(m_proxySocket);

    // ConnectEx() needs a bound socket
    if (!ProxyRelayUtil::bindAny(m_proxySocket, family))
        return false;

    ProxyRelayUtil::setKeepAlive(m_proxySocket);

    return loop()->associate(m_proxySocket);
}

bool ProxyRelayProxyConn::postConnect(const SOCKADDR_STORAGE &sa, int saLen)
{
    beginOp(m_connectOp);

    const bool ok = loop()->connectEx()(m_proxySocket, reinterpret_cast<const SOCKADDR *>(&sa),
            saLen, nullptr, 0, nullptr, &m_connectOp);

    return checkPosted(ok);
}

bool ProxyRelayProxyConn::startHandshake()
{
    m_state = StateHandshake;

    m_handshake = createHandshake();
    m_handshake->start();

    if (isHandshakeFailed())
        return false;

    return sendHandshakeOutput() && m_down.pump();
}

bool ProxyRelayProxyConn::sendHandshakeOutput()
{
    if (m_handshakeSending)
        return true;

    if (m_handshakeOutput.isEmpty()) {
        m_handshakeOutput = m_handshake->takeOutput();
    }

    if (m_handshakeOutput.isEmpty())
        return true;

    m_handshakeSending = true;

    return postSend(m_proxySocket, m_handshakeSendOp, m_handshakeOutput.constData(),
            m_handshakeOutput.size());
}

bool ProxyRelayProxyConn::processHandshakeReply()
{
    if (m_down.isEof()) {
        connFailed("Proxy closed the connection");
        return false;
    }

    const int consumed = m_handshake->processInput(m_down.data(), m_down.dataSize());

    // The rest is the tunnel's data
    m_down.skip(consumed);

    if (isHandshakeFailed())
        return false;

    if (!sendHandshakeOutput())
        return false;

    return m_handshake->isDone() ? tryStartTunnel() : m_down.pump();
}

bool ProxyRelayProxyConn::isHandshakeFailed()
{
    if (!m_handshake->isFailed())
        return false;

    handshakeFailed();

    return true;
}

void ProxyRelayProxyConn::handshakeFailed()
{
    if (m_handshake->isTargetFailed()) {
        targetFailed(m_handshake->errorString());
        return;
    }

    connFailed(m_handshake->errorString());
}

bool ProxyRelayProxyConn::tryStartTunnel()
{
    // After the handshake's output is sent
    if (m_handshakeSending)
        return true;

    m_state = StateTunnel;

    stopTimer();

    const bool ok = startTunnel();

    if (ok) {
        m_tunnelCounted = true;
        loop()->relay()->proxyTunnelStarted(m_proxy.id, isUdpAssoc());
    }

    m_handshake.reset();

    return ok;
}
