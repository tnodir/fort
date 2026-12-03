#include "proxyrelaylistener.h"

#include <QLoggingCategory>

#include <mswsock.h>

#include "proxyrelay.h"
#include "proxyrelayloop.h"

namespace {

const QLoggingCategory LC("proxy.relayListener");

}

ProxyRelayListener::ProxyRelayListener(ProxyRelayLoop *loop) : ProxyRelayIo(loop) { }

ProxyRelayListener::~ProxyRelayListener()
{
    ProxyRelayUtil::closeSocket(m_socket);

    for (AcceptOp &op : m_acceptOps) {
        ProxyRelayUtil::closeSocket(op.socket);
    }
}

bool ProxyRelayListener::listen(bool isIPv6, quint16 port)
{
    m_family = isIPv6 ? AF_INET6 : AF_INET;

    m_socket = ProxyRelayUtil::createSocket(m_family);
    if (m_socket == INVALID_SOCKET)
        return false;

    const QHostAddress address = isIPv6 ? QHostAddress::LocalHostIPv6 : QHostAddress::LocalHost;

    if (!ProxyRelayUtil::bindAddress(m_socket, address, port) || ::listen(m_socket, SOMAXCONN) != 0)
        return false;

    m_port = ProxyRelayUtil::localPort(m_socket);

    return m_port != 0;
}

bool ProxyRelayListener::start()
{
    return postIdleAccepts() != 0;
}

int ProxyRelayListener::postIdleAccepts()
{
    int pendingCount = 0;

    for (AcceptOp &op : m_acceptOps) {
        if (op.socket != INVALID_SOCKET || postAccept(op)) {
            ++pendingCount;
        }
    }

    return pendingCount;
}

void ProxyRelayListener::close()
{
    setClosed();

    ProxyRelayUtil::closeSocket(m_socket);
}

void ProxyRelayListener::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    Q_UNUSED(bytes);

    AcceptOp &acceptOp = static_cast<AcceptOp &>(*op);
    SOCKET socket = std::exchange(acceptOp.socket, INVALID_SOCKET);

    if (error == 0
            && setsockopt(socket, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT,
                       reinterpret_cast<const char *>(&m_socket), sizeof(m_socket))
                    == 0) {
        loop()->addConn(socket);
    } else {
        ProxyRelayUtil::closeSocket(socket);
    }

    if (!postAccept(acceptOp)) {
        qCWarning(LC) << "Accept error:" << WSAGetLastError();
    }
}

bool ProxyRelayListener::postAccept(AcceptOp &op)
{
    op.socket = SOCKET(loop()->relay()->createAcceptSocket(m_family));

    if (op.socket != INVALID_SOCKET) {
        DWORD bytes = 0;

        beginOp(op);

        const bool ok = loop()->acceptEx()(
                m_socket, op.socket, op.addresses, 0, addressSize, addressSize, &bytes, &op);

        if (checkPosted(ok))
            return true;

        ProxyRelayUtil::closeSocket(op.socket);
    }

    // Retried by the loop: else its connections wait in the backlog
    loop()->startAcceptRetry();

    return false;
}
