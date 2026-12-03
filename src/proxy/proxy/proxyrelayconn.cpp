#include "proxyrelayconn.h"

#include <QLoggingCategory>

#include <mswsock.h>

#include "proxyrelay.h"

namespace {

const QLoggingCategory LC("proxy.relayConn");

}

ProxyRelayConn::ProxyRelayConn(ProxyRelayLoop *loop, SOCKET client) :
    ProxyRelayIo(loop),
    m_client(client),
    m_up(this, OpUpRecv, OpUpSend),
    m_down(this, OpDownRecv, OpDownSend)
{
    m_connectOp.type = OpConnect;
    m_handshakeSendOp.type = OpHandshakeSend;
}

ProxyRelayConn::~ProxyRelayConn()
{
    ProxyRelayUtil::closeSocket(m_client);
    ProxyRelayUtil::closeSocket(m_proxySocket);
}

void ProxyRelayConn::start()
{
    if (!(setupRedirect() && setupClient())) {
        close();
        return;
    }

    connectNext();
}

void ProxyRelayConn::close()
{
    stopHandshakeTimer();
    setClosed();

    ProxyRelayUtil::resetSocket(m_client);
    ProxyRelayUtil::resetSocket(m_proxySocket);
}

void ProxyRelayConn::handshakeTimedOut()
{
    qCWarning(LC) << "Proxy handshake timeout:" << m_proxy.id;

    close();
}

void ProxyRelayConn::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    if (op->type == OpConnect) {
        connectCompleted(error);
        return;
    }

    // An error or RST of either side resets both
    if (error != 0 || !processOp(op, bytes)) {
        close();
        return;
    }

    if (m_up.isFinished() && m_down.isFinished()) {
        closeGracefully();
    }
}

bool ProxyRelayConn::setupRedirect()
{
    const ProxyRelay *relay = loop()->relay();

    ProxyRedirect redirect;
    if (!relay->queryRedirect(qintptr(m_client), redirect)) {
        qCWarning(LC) << "Redirect query error:" << WSAGetLastError();
        return false;
    }

    if (!relay->proxyById(redirect.proxyId, m_proxy)) {
        qCWarning(LC) << "Proxy not found:" << redirect.proxyId;
        return false;
    }

    m_target = redirect.target;
    m_records = redirect.records;

    return true;
}

bool ProxyRelayConn::setupClient()
{
    ProxyRelayUtil::setKeepAlive(m_client);

    if (!loop()->associate(m_client))
        return false;

    // Receive the client's data while connecting
    m_up.setFrom(m_client);

    return m_up.pump();
}

void ProxyRelayConn::connectNext()
{
    while (m_addressIndex < m_proxy.addresses.size()) {
        const QHostAddress &address = m_proxy.addresses.at(m_addressIndex++);

        if (startConnect(address))
            return;

        ProxyRelayUtil::closeSocket(m_proxySocket);
    }

    qCWarning(LC) << "Proxy connection error:" << m_proxy.id;

    close();
}

bool ProxyRelayConn::startConnect(const QHostAddress &address)
{
    SOCKADDR_STORAGE sa;
    const int saLen = ProxyRelayUtil::toSockAddr(address, m_proxy.port, sa);
    if (saLen == 0)
        return false;

    m_proxySocket = ProxyRelayUtil::createSocket(sa.ss_family);

    return setupProxySocket(sa.ss_family) && postConnect(sa, saLen);
}

bool ProxyRelayConn::setupProxySocket(int family)
{
    if (m_proxySocket == INVALID_SOCKET)
        return false;

    // Exempts the connection from the redirection
    if (!m_records.isEmpty() && !ProxyRelayUtil::setRedirectRecords(m_proxySocket, m_records))
        return false;

    // ConnectEx() needs a bound socket
    if (!ProxyRelayUtil::bindAny(m_proxySocket, family))
        return false;

    ProxyRelayUtil::setKeepAlive(m_proxySocket);

    return loop()->associate(m_proxySocket);
}

bool ProxyRelayConn::postConnect(const SOCKADDR_STORAGE &sa, int saLen)
{
    beginOp(m_connectOp);

    const bool ok = loop()->connectEx()(m_proxySocket, reinterpret_cast<const SOCKADDR *>(&sa),
            saLen, nullptr, 0, nullptr, &m_connectOp);

    return checkPosted(ok);
}

void ProxyRelayConn::connectCompleted(int error)
{
    if (error != 0) {
        ProxyRelayUtil::closeSocket(m_proxySocket);
        connectNext();
        return;
    }

    setsockopt(m_proxySocket, SOL_SOCKET, SO_UPDATE_CONNECT_CONTEXT, nullptr, 0);

    m_up.setTo(m_proxySocket);

    m_down.setFrom(m_proxySocket);
    m_down.setTo(m_client);

    if (!startHandshake()) {
        close();
    }
}

bool ProxyRelayConn::startHandshake()
{
    m_state = StateHandshake;

    startHandshakeTimer();

    m_handshake = ProxyHandshake::create(m_proxy, m_target);
    m_handshake->start();

    return sendHandshakeOutput() && m_down.pump();
}

void ProxyRelayConn::startHandshakeTimer()
{
    m_handshakeTimer = loop()->startHandshakeTimer(this);
    m_handshakeTimed = true;
}

void ProxyRelayConn::stopHandshakeTimer()
{
    if (!m_handshakeTimed)
        return;

    m_handshakeTimed = false;
    loop()->stopHandshakeTimer(m_handshakeTimer);
}

bool ProxyRelayConn::sendHandshakeOutput()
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

bool ProxyRelayConn::handshakeSent(DWORD bytes)
{
    m_handshakeSending = false;
    m_handshakeOutput.remove(0, bytes);

    if (!sendHandshakeOutput())
        return false;

    return m_handshake->isDone() ? tryStartTunnel() : true;
}

bool ProxyRelayConn::processHandshakeReply()
{
    if (m_down.isEof()) {
        qCWarning(LC) << "Proxy closed the connection:" << m_proxy.id;
        return false;
    }

    const int consumed = m_handshake->processInput(m_down.data(), m_down.dataSize());

    // The rest is the tunnel's data
    m_down.skip(consumed);

    if (m_handshake->isFailed()) {
        qCWarning(LC) << "Proxy handshake error:" << m_proxy.id << m_handshake->errorString();
        return false;
    }

    if (!sendHandshakeOutput())
        return false;

    return m_handshake->isDone() ? tryStartTunnel() : m_down.pump();
}

bool ProxyRelayConn::tryStartTunnel()
{
    // After the handshake's output is sent
    if (m_handshakeSending)
        return true;

    m_state = StateTunnel;
    m_handshake.reset();

    stopHandshakeTimer();

    return m_up.release() && m_down.release();
}

bool ProxyRelayConn::processOp(ProxyRelayOp *op, DWORD bytes)
{
    switch (op->type) {
    case OpHandshakeSend:
        return handshakeSent(bytes);
    case OpUpRecv:
        m_up.recvCompleted(bytes);
        return m_up.pump();
    case OpUpSend:
        m_up.sendCompleted(bytes);
        return m_up.pump();
    case OpDownRecv:
        return downReceived(bytes);
    case OpDownSend:
        m_down.sendCompleted(bytes);
        return m_down.pump();
    }

    return false;
}

bool ProxyRelayConn::downReceived(DWORD bytes)
{
    m_down.recvCompleted(bytes);

    if (m_state == StateHandshake) {
        return processHandshakeReply();
    }

    return m_down.pump();
}

void ProxyRelayConn::closeGracefully()
{
    stopHandshakeTimer();
    setClosed();

    ProxyRelayUtil::closeSocket(m_client);
    ProxyRelayUtil::closeSocket(m_proxySocket);
}
