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

    static bool sendAll(SOCKET socket, const QByteArray &data);
    static QByteArray recvExact(SOCKET socket, int size);

    // Receives till the end of data; the error is WSAGetLastError()'s
    static QByteArray recvAll(SOCKET socket, int &error);
};

// Serves one connection: the handshake, then echoes the data till its end
class FakeProxy
{
public:
    struct Options
    {
        ProxyType type = ProxyTypeSocks5;

        bool resetAfterHandshake = false;
        bool silent = false; // no handshake's reply

        QByteArray userName;
        QByteArray password;

        QByteArray greeting; // sent with the handshake's reply
    };

    explicit FakeProxy(const Options &options);
    ~FakeProxy();

    const Options &options() const { return m_options; }

    quint16 port() const { return m_port; }

    // The SOCKS5 connect's address and port, the HTTP request's headers
    const QByteArray &request() const { return m_request; }

    bool start();
    void wait();

private:
    void serve();

    bool handshake(SOCKET socket);
    static void waitClose(SOCKET socket);

    bool socks5Handshake(SOCKET socket);
    bool socks5Auth(SOCKET socket);
    bool socks5Connect(SOCKET socket);

    bool httpHandshake(SOCKET socket);

    static void echo(SOCKET socket);

private:
    quint16 m_port = 0;

    SOCKET m_socket = INVALID_SOCKET;

    Options m_options;

    QByteArray m_request;

    std::thread m_thread;
};

#endif // FAKEPROXY_H
