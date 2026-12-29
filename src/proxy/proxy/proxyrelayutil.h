#ifndef PROXYRELAYUTIL_H
#define PROXYRELAYUTIL_H

#include <QByteArrayView>
#include <QHostAddress>

#ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

class ProxyRelayUtil
{
public:
    static constexpr int redirectRecordsMaxSize = 4096;

    static SOCKET createSocket(int family, int type = SOCK_STREAM);

    static void closeSocket(SOCKET &socket);
    static void resetSocket(SOCKET &socket);

    // Returns the address' size, 0 for an invalid address
    static int toSockAddr(const QHostAddress &address, quint16 port, SOCKADDR_STORAGE &sa);
    static int sockAddrSize(const SOCKADDR_INET &sa)
    {
        return (sa.si_family == AF_INET6) ? sizeof(SOCKADDR_IN6) : sizeof(SOCKADDR_IN);
    }

    // Before the bind: no other socket binds the port, even with SO_REUSEADDR
    static bool setExclusiveAddrUse(SOCKET socket);

    // Before the bind: an ephemeral port is allocated by the connect, shared by the destinations
    // (Windows 10+)
    static bool setReuseUnicastPort(SOCKET socket);

    static bool bindAddress(SOCKET socket, const QHostAddress &address, quint16 port = 0);
    static bool bindAny(SOCKET socket, int family);

    static quint16 localPort(SOCKET socket);
    static QHostAddress localAddress(SOCKET socket); // null on error

    static bool setKeepAlive(SOCKET socket);

    static bool setRedirectRecords(SOCKET socket, const QByteArray &records);

    static bool setNonBlocking(SOCKET socket);

    // Else an ICMP "Port Unreachable" fails the next receive
    static bool disableUdpConnReset(SOCKET socket);

    // The received datagrams' control data gets their redirect context and records
    static bool setRecvRedirect(SOCKET socket, int family);

    // The control data of a datagram to send, empty for no records
    static QByteArray redirectRecordsControl(int family, const QByteArray &records);

    // A datagram of the parts by a non-blocking socket
    static bool sendMsg(
            SOCKET socket, std::initializer_list<QByteArrayView> parts, const QByteArray &control);
};

#endif // PROXYRELAYUTIL_H
