#include "proxyrelaytcplistener.h"

#include <QLoggingCategory>

#include <mswsock.h>

#include "proxyrelay.h"
#include "proxyrelayloop.h"

namespace {

const QLoggingCategory LC("proxy.relayTcpListener");

}

ProxyRelayTcpListener::ProxyRelayTcpListener(ProxyRelayLoop *loop) : ProxyRelayListener(loop) { }

int ProxyRelayTcpListener::postIdleOps()
{
    int pendingCount = 0;

    for (AcceptOp &op : m_acceptOps) {
        if (op.socket != INVALID_SOCKET || postAccept(op)) {
            ++pendingCount;
        }
    }

    return pendingCount;
}

void ProxyRelayTcpListener::close()
{
    ProxyRelayListener::close();

    for (AcceptOp &op : m_acceptOps) {
        ProxyRelayUtil::closeSocket(op.socket);
    }
}

bool ProxyRelayTcpListener::setupSocket()
{
    return ::listen(socket(), SOMAXCONN) == 0;
}

void ProxyRelayTcpListener::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    Q_UNUSED(bytes);

    AcceptOp &acceptOp = static_cast<AcceptOp &>(*op);
    SOCKET acceptSocket = std::exchange(acceptOp.socket, INVALID_SOCKET);

    const SOCKET listenSocket = socket();

    if (error == 0
            && setsockopt(acceptSocket, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT,
                       reinterpret_cast<const char *>(&listenSocket), sizeof(listenSocket))
                    == 0) {
        loop()->addConn(acceptSocket);
    } else {
        ProxyRelayUtil::closeSocket(acceptSocket);
    }

    if (!postAccept(acceptOp)) {
        qCWarning(LC) << "Accept error:" << WSAGetLastError();
    }
}

bool ProxyRelayTcpListener::postAccept(AcceptOp &op)
{
    op.socket = SOCKET(loop()->relay()->createAcceptSocket(family()));

    if (op.socket != INVALID_SOCKET) {
        DWORD bytes = 0;

        beginOp(op);

        const bool ok = loop()->acceptEx()(
                socket(), op.socket, op.addresses, 0, addressSize, addressSize, &bytes, &op);

        if (checkPosted(ok))
            return true;

        ProxyRelayUtil::closeSocket(op.socket);
    }

    // Retried by the loop: else its connections wait in the backlog
    loop()->startPostRetry();

    return false;
}
