#ifndef FAKEPROXY_H
#define FAKEPROXY_H

#include <QByteArray>

#include <thread>

#include <proxy/proxyrelayutil.h>
#include <proxy/proxyserver.h>

// Blocking sockets' helpers with a hang guard
class TestSocket
{
public:
    static SOCKET connectTo(quint16 port);

    static void setTimeout(SOCKET socket);

    // Bound to the loopback address
    static SOCKET bindUdp();

    static bool sendAll(SOCKET socket, const QByteArray &data);
    static QByteArray recvExact(SOCKET socket, int size);

    // Receives till the end of data; the error is WSAGetLastError()'s
    static QByteArray recvAll(SOCKET socket, int &error);

    static bool sendTo(SOCKET socket, quint16 port, const QByteArray &data);
    static QByteArray recvDatagram(SOCKET socket);
};

// Serves the connections in turn: the handshake, then echoes the data till its end (serveTunnel())
// or the UDP association's datagrams till the control connection's end
class FakeProxy
{
public:
    struct Options
    {
        ProxyType type = ProxyTypeSocks5;

        bool resetAfterHandshake = false;
        bool silent = false; // no handshake's reply
        bool silentRequest = false; // no SOCKS5 request's reply: of a silent target
        bool udpFragment = false; // a fragment is sent before the first datagram's echo
        bool udpDomainBound = false; // the UDP association's reply has a domain name

        quint8 connsCount = 1;

        quint8 socks5Reply = 0x00; // of the CONNECT request
        quint8 udpReply = 0x00; // of the UDP association: 07 "Command not supported" refuses UDP

        QByteArray httpStatus = "200 Connection established"; // of the CONNECT's reply

        // The CONNECT request's address and port replied by socks5Reply, empty for any
        QByteArray failedTarget;

        QByteArray userName;
        QByteArray password;

        QByteArray greeting; // sent with the handshake's reply
    };

    explicit FakeProxy(const Options &options);
    virtual ~FakeProxy();

    const Options &options() const { return m_options; }

    quint16 port() const { return m_port; }

    // Of the loopback address and the options' credentials
    ProxyServer server(quint8 id = 1) const;

    // The last SOCKS5 request's address (a domain prefixed by its length) and port,
    // the HTTP request's headers
    const QByteArray &request() const { return m_request; }

    // The first datagram's SOCKS5 UDP header of an IPv4 address
    const QByteArray &udpHeader() const { return m_udpHeader; }

    // The UDP association's control connection was closed by the relay
    bool udpAssocClosed() const { return m_udpAssocClosed; }

    // The UDP association's received datagrams
    int udpDatagramsCount() const { return m_udpDatagramsCount; }

    // Another connection waits to be accepted
    bool hasPendingConn() const;

    bool start();
    void wait();

protected:
    // The tunnel's data after the CONNECT
    virtual void serveTunnel(SOCKET socket);

    static void waitClose(SOCKET socket);

private:
    void serve();
    void serveConn();

    bool handshake(SOCKET socket);

    bool socks5Handshake(SOCKET socket);
    bool socks5Auth(SOCKET socket);
    bool socks5Connect(SOCKET socket);
    bool socks5UdpAssociate(SOCKET socket);

    bool httpHandshake(SOCKET socket);

    static void echo(SOCKET socket);

    void udpEcho(SOCKET socket);
    void udpEchoDatagram(const QByteArray &datagram, const SOCKADDR_STORAGE &from, int fromLen);

private:
    bool m_udpAssocClosed = false;

    quint16 m_port = 0;

    int m_udpDatagramsCount = 0;

    SOCKET m_socket = INVALID_SOCKET;
    SOCKET m_udpSocket = INVALID_SOCKET;

    Options m_options;

    QByteArray m_request;
    QByteArray m_udpHeader;

    std::thread m_thread;
};

#endif // FAKEPROXY_H
