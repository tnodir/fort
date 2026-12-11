#include "proxyrelayudplistener.h"

#include <QLoggingCategory>

#include "proxyrelay.h"
#include "proxyrelayloop.h"
#include "proxyrelayudpassoc.h"

namespace {

const QLoggingCategory LC("proxy.relayUdpListener");

int sockAddrSize(const SOCKADDR_STORAGE &sa)
{
    return (sa.ss_family == AF_INET6) ? sizeof(SOCKADDR_IN6) : sizeof(SOCKADDR_IN);
}

}

ProxyRelayUdpListener::ProxyRelayUdpListener(ProxyRelayLoop *loop) : ProxyRelayListener(loop) { }

int ProxyRelayUdpListener::postIdleOps()
{
    int pendingCount = 0;

    for (RecvOp &op : m_recvOps) {
        if (op.pending || postRecv(op)) {
            ++pendingCount;
        }
    }

    return pendingCount;
}

void ProxyRelayUdpListener::sendTo(const char *data, int size, const QByteArray &address)
{
    if (::sendto(socket(), data, size, 0, reinterpret_cast<const SOCKADDR *>(address.constData()),
                address.size())
            == SOCKET_ERROR) {
        qCDebug(LC) << "Send error:" << WSAGetLastError();
    }
}

void ProxyRelayUdpListener::removeAssoc(const QByteArray &key)
{
    m_assocs.remove(key);
}

void ProxyRelayUdpListener::close()
{
    for (ProxyRelayUdpAssoc *assoc : std::as_const(m_assocs)) {
        assoc->detachListener();
    }
    m_assocs.clear();

    ProxyRelayListener::close();
}

bool ProxyRelayUdpListener::setupSocket()
{
    const SOCKET s = socket();

    return ProxyRelayUtil::setRecvRedirect(s, family()) && ProxyRelayUtil::setNonBlocking(s)
            && ProxyRelayUtil::disableUdpConnReset(s);
}

void ProxyRelayUdpListener::opCompleted(ProxyRelayOp *op, DWORD bytes, int error)
{
    RecvOp &recvOp = static_cast<RecvOp &>(*op);
    recvOp.pending = false;

    if (error == 0) {
        processDatagram(recvOp, bytes);
    }

    if (!postRecv(recvOp)) {
        qCWarning(LC) << "Receive error:" << WSAGetLastError();
    }
}

bool ProxyRelayUdpListener::postRecv(RecvOp &op)
{
    op.buf = { .len = sizeof(op.data), .buf = op.data };

    op.msg = {};
    op.msg.name = reinterpret_cast<SOCKADDR *>(&op.from);
    op.msg.namelen = sizeof(op.from);
    op.msg.lpBuffers = &op.buf;
    op.msg.dwBufferCount = 1;
    op.msg.Control = { .len = sizeof(op.control), .buf = op.control };

    beginOp(op);

    const bool ok = loop()->wsaRecvMsg()(socket(), &op.msg, nullptr, &op, nullptr) == 0;

    op.pending = checkPosted(ok);
    if (op.pending)
        return true;

    // Retried by the loop: else the datagrams are dropped
    loop()->startPostRetry();

    return false;
}

void ProxyRelayUdpListener::processDatagram(const RecvOp &op, DWORD bytes)
{
    if ((op.msg.dwFlags & MSG_CTRUNC) != 0) {
        qCDebug(LC) << "Truncated control data";
        return;
    }

    ProxyRedirect redirect;
    if (!loop()->relay()->datagramRedirect(op.control, int(op.msg.Control.len), redirect)) {
        qCDebug(LC) << "Datagram without the redirect context";
        return;
    }

    const QByteArray clientAddress(reinterpret_cast<const char *>(&op.from), sockAddrSize(op.from));

    ProxyRelayUdpAssoc *assoc = assocOf(clientAddress, redirect);

    assoc->sendUp(redirect.target, op.data, int(bytes));

    loop()->checkIoDone(assoc);
}

ProxyRelayUdpAssoc *ProxyRelayUdpListener::assocOf(
        const QByteArray &clientAddress, const ProxyRedirect &redirect)
{
    const QByteArray key = ProxyRelayUdpAssoc::makeKey(clientAddress, redirect.proxyId);

    ProxyRelayUdpAssoc *assoc = m_assocs.value(key);
    if (assoc)
        return assoc;

    assoc = new ProxyRelayUdpAssoc(loop(), this, clientAddress, redirect.proxyId);
    m_assocs.insert(key, assoc);

    loop()->addIo(assoc);

    // Removes itself on a failure
    assoc->start(redirect.records);

    return assoc;
}
