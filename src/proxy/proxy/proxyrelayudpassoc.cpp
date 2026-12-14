#include "proxyrelayudpassoc.h"

#include <QLoggingCategory>

#include "proxyrelay.h"
#include "proxyrelayudplistener.h"
#include "socks5handshake.h"

namespace {

const QLoggingCategory LC("proxy.relayUdpAssoc");

// The control connection's reply only
inline constexpr int downHeldBufferSize = 512;

inline constexpr int idleTimeout = 120 * 1000;

inline constexpr int pendingDatagramsMaxCount = 16;
inline constexpr int pendingDatagramsMaxSize = 64 * 1024;

}

ProxyRelayUdpAssocKey ProxyRelayUdpAssocKey::make(
        const SOCKADDR *address, int addressSize, quint8 proxyId)
{
    // The unused bytes are compared too
    ProxyRelayUdpAssocKey key;
    memset(&key, 0, sizeof(key));

    key.proxyId = proxyId;
    memcpy(&key.clientAddress, address, qMin(size_t(addressSize), sizeof(key.clientAddress)));

    return key;
}

ProxyRelayUdpAssoc::ProxyRelayUdpAssoc(
        ProxyRelayLoop *loop, ProxyRelayUdpListener *listener, const ProxyRelayUdpAssocKey &key) :
    ProxyRelayProxyConn(loop, downHeldBufferSize), m_listener(listener), m_key(key)
{
    m_udpRecvOp.type = OpUdpRecv;
}

ProxyRelayUdpAssoc::~ProxyRelayUdpAssoc()
{
    ProxyRelayUtil::closeSocket(m_udpSocket);
}

void ProxyRelayUdpAssoc::start(const QByteArray &records)
{
    m_records = records;

    // The control connection is the proxy's own one
    if (!setupProxy(m_key.proxyId, /*records=*/ {})) {
        close();
        return;
    }

    // The proxy's type changed after the driver redirected the datagram
    if (proxy().type != ProxyTypeSocks5) {
        qCWarning(LC) << "Proxy without UDP:" << m_key.proxyId;
        close();
        return;
    }

    connectProxy();
}

void ProxyRelayUdpAssoc::sendUp(const ProxyTarget &target, const char *data, int size)
{
    if (isClosed())
        return;

    m_lastActivity = GetTickCount64();

    char header[Socks5Handshake::udpHeaderMaxSize];
    const int headerSize = Socks5Handshake::writeUdpHeader(target, header);

    if (m_udpSocket == INVALID_SOCKET) {
        queueDatagram(QByteArray(header, headerSize).append(data, size));
        return;
    }

    sendDatagram({ QByteArrayView(header, headerSize), QByteArrayView(data, size) });
}

void ProxyRelayUdpAssoc::close()
{
    const bool refused = (m_udpSocket == INVALID_SOCKET);

    closeProxyConn(/*reset=*/false);

    ProxyRelayUtil::closeSocket(m_udpSocket);

    if (ProxyRelayUdpListener *listener = std::exchange(m_listener, nullptr)) {
        listener->removeAssoc(m_key, refused);
    }
}

bool ProxyRelayUdpAssoc::processOp(ProxyRelayOp *op, DWORD bytes)
{
    if (op->type == OpUdpRecv) {
        return udpReceived();
    }

    return ProxyRelayProxyConn::processOp(op, bytes);
}

void ProxyRelayUdpAssoc::timedOut()
{
    if (!isTunnel()) {
        ProxyRelayProxyConn::timedOut();
        return;
    }

    const quint64 idleTime = GetTickCount64() - m_lastActivity;

    if (idleTime >= idleTimeout) {
        close();
        return;
    }

    startTimer(int(idleTimeout - idleTime));
}

std::unique_ptr<ProxyHandshake> ProxyRelayUdpAssoc::createHandshake() const
{
    ProxyTarget target;
    target.address = QHostAddress::AnyIPv4;

    return std::make_unique<Socks5Handshake>(proxy(), target, Socks5Handshake::CommandUdpAssociate);
}

void ProxyRelayUdpAssoc::handshakeFailed()
{
    if (!handshake()->isUdpRefused()) {
        ProxyRelayProxyConn::handshakeFailed();
        return;
    }

    qCWarning(LC) << "Proxy refuses UDP:" << proxy().id;

    loop()->relay()->proxyUdpRefused(proxy().id);
}

bool ProxyRelayUdpAssoc::startTunnel()
{
    const auto socks5 = static_cast<const Socks5Handshake *>(handshake());

    if (!setupUdpSocket(socks5->bound())) {
        connFailed(QString("Proxy UDP relay error: %1").arg(WSAGetLastError()));

        // Refused
        ProxyRelayUtil::closeSocket(m_udpSocket);
        return false;
    }

    sendPendingDatagrams();

    m_lastActivity = GetTickCount64();
    startTimer(idleTimeout);

    return tunnelReceived();
}

bool ProxyRelayUdpAssoc::tunnelReceived()
{
    // The association ends with its control connection
    if (down().isEof())
        return false;

    down().skip(down().dataSize());

    return down().pump();
}

QHostAddress ProxyRelayUdpAssoc::relayAddress(const ProxyTarget &bound) const
{
    // Of the control connection's address
    if (bound.address == QHostAddress::AnyIPv4 || bound.address == QHostAddress::AnyIPv6) {
        return proxyAddress();
    }

    // Null for a domain name
    return bound.address;
}

bool ProxyRelayUdpAssoc::setupUdpSocket(const ProxyTarget &bound)
{
    SOCKADDR_STORAGE sa;
    const int saLen = ProxyRelayUtil::toSockAddr(relayAddress(bound), bound.port, sa);
    if (saLen == 0)
        return false;

    m_udpSocket = ProxyRelayUtil::createSocket(sa.ss_family, SOCK_DGRAM);
    if (m_udpSocket == INVALID_SOCKET)
        return false;

    // Exempts the datagrams from the redirection
    m_recordsControl =
            ProxyRelayUtil::redirectRecordsControl(sa.ss_family, std::exchange(m_records, {}));

    if (!(ProxyRelayUtil::setNonBlocking(m_udpSocket)
                && ProxyRelayUtil::disableUdpConnReset(m_udpSocket)))
        return false;

    // Receives from the proxy's relay only
    if (::connect(m_udpSocket, reinterpret_cast<const SOCKADDR *>(&sa), saLen) != 0)
        return false;

    return loop()->associate(m_udpSocket) && postUdpRecv();
}

bool ProxyRelayUdpAssoc::postUdpRecv()
{
    return postPeek(m_udpSocket, m_udpRecvOp);
}

bool ProxyRelayUdpAssoc::udpReceived()
{
    const int size = loop()->recvRelay(m_udpSocket);
    if (size != SOCKET_ERROR) {
        sendDown(loop()->relayData(), size);
    } else if (WSAGetLastError() != WSAEWOULDBLOCK) {
        return false;
    }

    return postUdpRecv();
}

void ProxyRelayUdpAssoc::sendDown(const char *data, int size)
{
    ProxyTarget source;
    const int headerSize = Socks5Handshake::readUdpHeader(data, size, source);

    // Drops the fragments
    if (headerSize >= 0 && m_listener) {
        m_lastActivity = GetTickCount64();

        m_listener->sendTo(data + headerSize, size - headerSize, m_key.clientAddress);
    }
}

void ProxyRelayUdpAssoc::queueDatagram(const QByteArray &datagram)
{
    const int pendingSize = m_pendingDatagramsSize + int(datagram.size());

    if (m_pendingDatagrams.size() >= pendingDatagramsMaxCount
            || pendingSize > pendingDatagramsMaxSize) {
        qCDebug(LC) << "Pending datagram dropped:" << proxy().id;
        return;
    }

    m_pendingDatagrams.append(datagram);
    m_pendingDatagramsSize = pendingSize;
}

void ProxyRelayUdpAssoc::sendPendingDatagrams()
{
    const QList<QByteArray> datagrams = std::exchange(m_pendingDatagrams, {});
    m_pendingDatagramsSize = 0;

    for (const QByteArray &datagram : datagrams) {
        sendDatagram({ datagram });
    }
}

void ProxyRelayUdpAssoc::sendDatagram(std::initializer_list<QByteArrayView> parts)
{
    if (!ProxyRelayUtil::sendMsg(m_udpSocket, parts, m_recordsControl)) {
        qCDebug(LC) << "Send error:" << WSAGetLastError();
    }
}
