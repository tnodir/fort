#include "proxyrelayconn.h"

#include <QLoggingCategory>

#include "proxyrelay.h"

namespace {

const QLoggingCategory LC("proxy.relayConn");

}

ProxyRelayConn::ProxyRelayConn(ProxyRelayLoop *loop, SOCKET client) :
    ProxyRelayProxyConn(loop), m_client(client), m_up(this, OpUpRecv, OpUpSend)
{
}

ProxyRelayConn::~ProxyRelayConn()
{
    ProxyRelayUtil::closeSocket(m_client);
}

void ProxyRelayConn::start()
{
    if (!(setupRedirect() && setupClient())) {
        close();
        return;
    }

    connectProxy();
}

void ProxyRelayConn::close()
{
    closeProxyConn(/*reset=*/true);

    ProxyRelayUtil::resetSocket(m_client);
}

void ProxyRelayConn::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    // An error or RST of either side resets both
    ProxyRelayProxyConn::opCompleted(op, bytes, error);

    if (isClosed())
        return;

    if (m_up.isFinished() && down().isFinished()) {
        closeGracefully();
    }
}

bool ProxyRelayConn::processOp(ProxyRelayOp *op, DWORD bytes)
{
    switch (op->type) {
    case OpUpRecv:
        m_up.recvCompleted();
        return m_up.pump();
    case OpUpSend:
        m_up.sendCompleted(bytes);
        return m_up.pump();
    }

    return ProxyRelayProxyConn::processOp(op, bytes);
}

std::unique_ptr<ProxyHandshake> ProxyRelayConn::createHandshake() const
{
    return ProxyHandshake::create(proxy(), m_target);
}

bool ProxyRelayConn::startTunnel()
{
    m_up.setTo(proxySocket());

    return m_up.release() && down().release();
}

bool ProxyRelayConn::tunnelReceived()
{
    return down().pump();
}

bool ProxyRelayConn::setupRedirect()
{
    ProxyRedirect redirect;
    if (!loop()->relay()->queryRedirect(qintptr(m_client), redirect)) {
        qCWarning(LC) << "Redirect query error:" << WSAGetLastError();
        return false;
    }

    m_target = redirect.target;

    return setupProxy(redirect.proxyId, redirect.processId, redirect.records);
}

bool ProxyRelayConn::setupClient()
{
    ProxyRelayUtil::setKeepAlive(m_client);

    // The pipes' receives and sends are non-blocking
    if (!(ProxyRelayUtil::setNonBlocking(m_client) && loop()->associate(m_client)))
        return false;

    m_up.setFrom(m_client);
    down().setTo(m_client);

    // Receive the client's data while connecting
    return m_up.pump();
}

void ProxyRelayConn::closeGracefully()
{
    closeProxyConn(/*reset=*/false);

    ProxyRelayUtil::closeSocket(m_client);
}
