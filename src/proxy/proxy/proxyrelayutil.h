#ifndef PROXYRELAYUTIL_H
#define PROXYRELAYUTIL_H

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

    // Before the bind: no other socket binds the port, even with SO_REUSEADDR
    static bool setExclusiveAddrUse(SOCKET socket);

    // Before the bind: an ephemeral port is allocated by the connect, shared by the destinations
    // (Windows 10+)
    static bool setReuseUnicastPort(SOCKET socket);

    static bool bindAddress(SOCKET socket, const QHostAddress &address, quint16 port = 0);
    static bool bindAny(SOCKET socket, int family);

    static quint16 localPort(SOCKET socket);

    static bool setKeepAlive(SOCKET socket);

    static bool setRedirectRecords(SOCKET socket, const QByteArray &records);

    static bool setNonBlocking(SOCKET socket);
};

#endif // PROXYRELAYUTIL_H
