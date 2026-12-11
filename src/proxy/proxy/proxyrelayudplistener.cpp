#include "proxyrelayudplistener.h"

#include <QLoggingCategory>

#include <algorithm>

#include "proxyrelay.h"
#include "proxyrelayloop.h"

namespace {

const QLoggingCategory LC("proxy.relayUdpListener");

}

ProxyRelayUdpListener::ProxyRelayUdpListener(ProxyRelayLoop *loop) : ProxyRelayListener(loop) { }

int ProxyRelayUdpListener::postIdleOps()
{
    return (m_recvPending || postRecv()) ? 1 : 0;
}

void ProxyRelayUdpListener::sendTo(const char *data, int size, const SOCKADDR_INET &address)
{
    if (::sendto(socket(), data, size, 0, reinterpret_cast<const SOCKADDR *>(&address),
                ProxyRelayUtil::sockAddrSize(address))
            == SOCKET_ERROR) {
        qCDebug(LC) << "Send error:" << WSAGetLastError();
    }
}

void ProxyRelayUdpListener::removeAssoc(const ProxyRelayUdpAssocKey &key)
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

void ProxyRelayUdpListener::opCompleted(ProxyRelayOp * /*op*/, DWORD /*bytes*/, int error)
{
    m_recvPending = false;

    if (error == 0) {
        recvDatagram();
    }

    if (!postRecv()) {
        qCWarning(LC) << "Receive error:" << WSAGetLastError();
    }
}

bool ProxyRelayUdpListener::postRecv()
{
    m_recvPending = postPeek(socket(), m_recvOp);
    if (m_recvPending)
        return true;

    // Retried by the loop: else the datagrams are dropped
    loop()->startPostRetry();

    return false;
}

void ProxyRelayUdpListener::recvDatagram()
{
    QByteArray &buffer = loop()->relayBuffer();
    WSABUF buf = { .len = ULONG(buffer.size()), .buf = buffer.data() };

    SOCKADDR_STORAGE from;
    char control[controlSize];

    WSAMSG msg = {};
    msg.name = reinterpret_cast<SOCKADDR *>(&from);
    msg.namelen = sizeof(from);
    msg.lpBuffers = &buf;
    msg.dwBufferCount = 1;
    msg.Control = { .len = sizeof(control), .buf = control };

    DWORD bytes = 0;
    if (loop()->wsaRecvMsg()(socket(), &msg, &bytes, nullptr, nullptr) != 0) {
        qCDebug(LC) << "Datagram receive error:" << WSAGetLastError();
        return;
    }

    processDatagram(msg, buffer.constData(), int(bytes));
}

void ProxyRelayUdpListener::processDatagram(const WSAMSG &msg, const char *data, int size)
{
    if ((msg.dwFlags & MSG_CTRUNC) != 0) {
        qCDebug(LC) << "Truncated control data";
        return;
    }

    ProxyRedirect redirect;
    if (!loop()->relay()->datagramRedirect(msg.Control.buf, int(msg.Control.len), redirect)) {
        qCDebug(LC) << "Datagram without the redirect context";
        return;
    }

    const auto key = ProxyRelayUdpAssocKey::make(msg.name, msg.namelen, redirect.proxyId);

    ProxyRelayUdpAssoc *assoc = assocOf(key, msg);

    assoc->sendUp(redirect.target, data, size);

    loop()->checkIoDone(assoc);
}

ProxyRelayUdpAssoc *ProxyRelayUdpListener::assocOf(
        const ProxyRelayUdpAssocKey &key, const WSAMSG &msg)
{
    ProxyRelayUdpAssoc *assoc = m_assocs.value(key);
    if (assoc)
        return assoc;

    if (m_assocs.size() >= loop()->udpAssocsMaxCount()) {
        closeLeastActiveAssoc();
    }

    assoc = new ProxyRelayUdpAssoc(loop(), this, key);
    m_assocs.insert(key, assoc);

    loop()->addIo(assoc);

    // Removes itself on a failure
    assoc->start(ProxyRelay::datagramRecords(msg.Control.buf, int(msg.Control.len)));

    return assoc;
}

void ProxyRelayUdpListener::closeLeastActiveAssoc()
{
    const auto it = std::min_element(m_assocs.cbegin(), m_assocs.cend(),
            [](const ProxyRelayUdpAssoc *a, const ProxyRelayUdpAssoc *b) {
                return a->lastActivity() < b->lastActivity();
            });
    if (it == m_assocs.cend())
        return;

    ProxyRelayUdpAssoc *assoc = *it;

    // Removes itself
    assoc->close();

    loop()->checkIoDone(assoc);
}
