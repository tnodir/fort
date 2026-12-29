#include "proxyrelayutil.h"

#include <QNetworkInterface>
#include <QVarLengthArray>

#include <mstcpip.h>
#include <mswsock.h>

namespace {

inline constexpr ULONG keepAliveTimeMsec = 30 * 1000;
inline constexpr ULONG keepAliveIntervalMsec = 5 * 1000;

// The IPV6_* redirect options have the same values
int ipLevel(int family)
{
    return (family == AF_INET6) ? IPPROTO_IPV6 : IPPROTO_IP;
}

bool setIpOption(SOCKET socket, int family, int option, DWORD value)
{
    return setsockopt(socket, ipLevel(family), option, reinterpret_cast<const char *>(&value),
                   sizeof(value))
            == 0;
}

}

SOCKET ProxyRelayUtil::createSocket(int family, int type)
{
    const int protocol = (type == SOCK_DGRAM) ? IPPROTO_UDP : IPPROTO_TCP;

    return WSASocketW(family, type, protocol, nullptr, 0, WSA_FLAG_OVERLAPPED);
}

void ProxyRelayUtil::closeSocket(SOCKET &socket)
{
    if (socket == INVALID_SOCKET)
        return;

    closesocket(socket);
    socket = INVALID_SOCKET;
}

void ProxyRelayUtil::resetSocket(SOCKET &socket)
{
    if (socket == INVALID_SOCKET)
        return;

    const LINGER linger = { .l_onoff = 1, .l_linger = 0 };
    setsockopt(
            socket, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char *>(&linger), sizeof(linger));

    closeSocket(socket);
}

int ProxyRelayUtil::toSockAddr(const QHostAddress &address, quint16 port, SOCKADDR_STORAGE &sa)
{
    sa = {};

    switch (address.protocol()) {
    case QAbstractSocket::IPv4Protocol: {
        auto sin = reinterpret_cast<SOCKADDR_IN *>(&sa);
        sin->sin_family = AF_INET;
        sin->sin_addr.s_addr = htonl(address.toIPv4Address());
        sin->sin_port = htons(port);
        return sizeof(SOCKADDR_IN);
    }
    case QAbstractSocket::IPv6Protocol: {
        auto sin6 = reinterpret_cast<SOCKADDR_IN6 *>(&sa);
        sin6->sin6_family = AF_INET6;
        const Q_IPV6ADDR ip = address.toIPv6Address();
        memcpy(&sin6->sin6_addr, ip.c, sizeof(ip.c));
        sin6->sin6_port = htons(port);
        sin6->sin6_scope_id = QNetworkInterface::interfaceIndexFromName(address.scopeId());
        return sizeof(SOCKADDR_IN6);
    }
    default:
        return 0;
    }
}

bool ProxyRelayUtil::setExclusiveAddrUse(SOCKET socket)
{
    const DWORD on = 1;

    return setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char *>(&on),
                   sizeof(on))
            == 0;
}

bool ProxyRelayUtil::setReuseUnicastPort(SOCKET socket)
{
    const DWORD on = 1;

    return setsockopt(socket, SOL_SOCKET, SO_REUSE_UNICASTPORT, reinterpret_cast<const char *>(&on),
                   sizeof(on))
            == 0;
}

bool ProxyRelayUtil::bindAddress(SOCKET socket, const QHostAddress &address, quint16 port)
{
    SOCKADDR_STORAGE sa;
    const int saLen = toSockAddr(address, port, sa);

    return saLen != 0 && bind(socket, reinterpret_cast<const SOCKADDR *>(&sa), saLen) == 0;
}

bool ProxyRelayUtil::bindAny(SOCKET socket, int family)
{
    return bindAddress(socket, family == AF_INET6 ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4);
}

quint16 ProxyRelayUtil::localPort(SOCKET socket)
{
    SOCKADDR_STORAGE sa = {};
    int saLen = sizeof(sa);

    if (getsockname(socket, reinterpret_cast<SOCKADDR *>(&sa), &saLen) != 0)
        return 0;

    return ntohs(sa.ss_family == AF_INET6 ? reinterpret_cast<const SOCKADDR_IN6 *>(&sa)->sin6_port
                                          : reinterpret_cast<const SOCKADDR_IN *>(&sa)->sin_port);
}

QHostAddress ProxyRelayUtil::localAddress(SOCKET socket)
{
    SOCKADDR_STORAGE sa = {};
    int saLen = sizeof(sa);

    if (getsockname(socket, reinterpret_cast<SOCKADDR *>(&sa), &saLen) != 0)
        return {};

    return QHostAddress(reinterpret_cast<const SOCKADDR *>(&sa));
}

bool ProxyRelayUtil::setKeepAlive(SOCKET socket)
{
    tcp_keepalive keepAlive = {
        .onoff = 1,
        .keepalivetime = keepAliveTimeMsec,
        .keepaliveinterval = keepAliveIntervalMsec,
    };
    DWORD bytes = 0;

    return WSAIoctl(socket, SIO_KEEPALIVE_VALS, &keepAlive, sizeof(keepAlive), nullptr, 0, &bytes,
                   nullptr, nullptr)
            == 0;
}

bool ProxyRelayUtil::setRedirectRecords(SOCKET socket, const QByteArray &records)
{
    DWORD bytes = 0;

    return WSAIoctl(socket, SIO_SET_WFP_CONNECTION_REDIRECT_RECORDS,
                   const_cast<char *>(records.constData()), DWORD(records.size()), nullptr, 0,
                   &bytes, nullptr, nullptr)
            == 0;
}

bool ProxyRelayUtil::setNonBlocking(SOCKET socket)
{
    u_long on = 1;

    return ioctlsocket(socket, FIONBIO, &on) == 0;
}

bool ProxyRelayUtil::disableUdpConnReset(SOCKET socket)
{
    BOOL on = FALSE;
    DWORD bytes = 0;

    return WSAIoctl(
                   socket, SIO_UDP_CONNRESET, &on, sizeof(on), nullptr, 0, &bytes, nullptr, nullptr)
            == 0;
}

bool ProxyRelayUtil::setRecvRedirect(SOCKET socket, int family)
{
    return setIpOption(socket, family, IP_WFP_REDIRECT_CONTEXT, 1)
            && setIpOption(socket, family, IP_WFP_REDIRECT_RECORDS, 1);
}

QByteArray ProxyRelayUtil::redirectRecordsControl(int family, const QByteArray &records)
{
    if (records.isEmpty())
        return {};

    const ULONG recordsSize = ULONG(records.size());

    QByteArray control(int(WSA_CMSG_SPACE(recordsSize)), '\0');

    auto cmsg = reinterpret_cast<WSACMSGHDR *>(control.data());
    cmsg->cmsg_len = WSA_CMSG_LEN(recordsSize);
    cmsg->cmsg_level = ipLevel(family);
    cmsg->cmsg_type = IP_WFP_REDIRECT_RECORDS;

    memcpy(WSA_CMSG_DATA(cmsg), records.constData(), recordsSize);

    return control;
}

bool ProxyRelayUtil::sendMsg(
        SOCKET socket, std::initializer_list<QByteArrayView> parts, const QByteArray &control)
{
    QVarLengthArray<WSABUF, 2> bufs;
    for (const QByteArrayView part : parts) {
        bufs.append({ .len = ULONG(part.size()), .buf = const_cast<char *>(part.data()) });
    }

    WSAMSG msg = {};
    msg.lpBuffers = bufs.data();
    msg.dwBufferCount = DWORD(bufs.size());

    // WSASendMsg() fails with WSAEFAULT on an empty control buffer
    if (!control.isEmpty()) {
        msg.Control = { .len = ULONG(control.size()),
            .buf = const_cast<char *>(control.constData()) };
    }

    DWORD bytes = 0;

    return WSASendMsg(socket, &msg, 0, &bytes, nullptr, nullptr) == 0;
}
