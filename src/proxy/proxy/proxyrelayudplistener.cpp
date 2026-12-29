#include "proxyrelayudplistener.h"

#include <QLoggingCategory>

#include <algorithm>

#include "proxyrelay.h"
#include "proxyrelayloop.h"

namespace {

const QLoggingCategory LC("proxy.relayUdpListener");

inline constexpr int refusalTimeout = 5 * 1000;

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

void ProxyRelayUdpListener::removeAssoc(const ProxyRelayUdpAssocKey &key, bool refused)
{
    m_assocs.remove(key);

    if (refused) {
        addRefusal(key);
    }
}

void ProxyRelayUdpListener::proxiesChangeDone()
{
    m_refusals.clear();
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

    ProxyRelayUdpAssoc *assoc = assocOf(key, redirect.processId, msg);
    if (!assoc)
        return;

    assoc->sendUp(redirect.target, data, size);

    loop()->checkIoDone(assoc);
}

ProxyRelayUdpAssoc *ProxyRelayUdpListener::assocOf(
        const ProxyRelayUdpAssocKey &key, quint32 processId, const WSAMSG &msg)
{
    ProxyRelayUdpAssoc *assoc = m_assocs.value(key);
    if (assoc)
        return assoc;

    if (isRefused(key) || loop()->relay()->isProxyUdpRefused(key.proxyId))
        return nullptr;

    if (m_assocs.size() >= loop()->udpAssocsMaxCount()) {
        closeLeastActiveAssoc();
    }

    assoc = new ProxyRelayUdpAssoc(loop(), this, key);
    m_assocs.insert(key, assoc);

    loop()->addIo(assoc);

    // Removes itself on a failure
    assoc->start(processId, ProxyRelay::datagramRecords(msg.Control.buf, int(msg.Control.len)));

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

    m_assocs.erase(it);

    // Not a refusal
    assoc->detachListener();
    assoc->close();

    loop()->checkIoDone(assoc);
}

bool ProxyRelayUdpListener::isRefused(const ProxyRelayUdpAssocKey &key)
{
    const auto it = m_refusals.constFind(key);
    if (it == m_refusals.cend())
        return false;

    if (GetTickCount64() < it.value())
        return true;

    m_refusals.erase(it);

    return false;
}

void ProxyRelayUdpListener::addRefusal(const ProxyRelayUdpAssocKey &key)
{
    const quint64 now = GetTickCount64();

    limitRefusals(now);

    m_refusals.insert(key, now + refusalTimeout);

    qCDebug(LC) << "Refused association's datagrams are dropped:" << key.proxyId;
}

void ProxyRelayUdpListener::limitRefusals(quint64 now)
{
    const int maxCount = loop()->udpAssocsMaxCount();
    if (m_refusals.size() < maxCount)
        return;

    m_refusals.removeIf([&](const auto &it) { return now >= it.value(); });
    if (m_refusals.size() < maxCount)
        return;

    // The earliest expiring
    const auto it = std::min_element(m_refusals.cbegin(), m_refusals.cend());
    if (it == m_refusals.cend())
        return;

    m_refusals.erase(it);
}
