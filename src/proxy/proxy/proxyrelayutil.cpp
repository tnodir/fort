#include "proxyrelayutil.h"

#include <QNetworkInterface>

#include <mstcpip.h>

namespace {

inline constexpr ULONG keepAliveTimeMsec = 30 * 1000;
inline constexpr ULONG keepAliveIntervalMsec = 5 * 1000;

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
