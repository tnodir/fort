#include "fakeproxy.h"

namespace {

inline constexpr DWORD timeoutMsec = 10 * 1000;
inline constexpr int httpHeadersMaxSize = 8 * 1024;

inline constexpr char socks5CommandUdpAssociate = 0x03;
inline constexpr int socks5UdpHeaderIPv4Size = 10;

QByteArray bytes(std::initializer_list<char> list)
{
    return QByteArray(list.begin(), qsizetype(list.size()));
}

// The address (a domain prefixed by its length) and port
QByteArray recvSocks5Address(SOCKET socket, char addressType)
{
    if (addressType != 0x03) {
        return TestSocket::recvExact(socket, (addressType == 0x01 ? 4 : 16) + 2);
    }

    const QByteArray domainSize = TestSocket::recvExact(socket, 1);
    if (domainSize.isEmpty())
        return {};

    return domainSize + TestSocket::recvExact(socket, quint8(domainSize.at(0)) + 2);
}

// Don't hang: waits for any of the sockets' data
bool waitRead(fd_set &readSet)
{
    const timeval timeout = { .tv_sec = timeoutMsec / 1000, .tv_usec = 0 };

    return select(0, &readSet, nullptr, nullptr, &timeout) > 0;
}

}

SOCKET TestSocket::connectTo(quint16 port)
{
    SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    SOCKADDR_STORAGE sa;
    const int saLen = ProxyRelayUtil::toSockAddr(QHostAddress::LocalHost, port, sa);

    if (connect(socket, reinterpret_cast<const SOCKADDR *>(&sa), saLen) != 0) {
        ProxyRelayUtil::closeSocket(socket);
        return INVALID_SOCKET;
    }

    setTimeout(socket);

    return socket;
}

void TestSocket::setTimeout(SOCKET socket)
{
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeoutMsec),
            sizeof(timeoutMsec));
}

SOCKET TestSocket::bindUdp()
{
    SOCKET socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (!ProxyRelayUtil::bindAddress(socket, QHostAddress::LocalHost)) {
        ProxyRelayUtil::closeSocket(socket);
        return INVALID_SOCKET;
    }

    setTimeout(socket);

    return socket;
}

bool TestSocket::sendAll(SOCKET socket, const QByteArray &data)
{
    int sent = 0;

    while (sent < data.size()) {
        const int n = send(socket, data.constData() + sent, int(data.size() - sent), 0);
        if (n <= 0)
            return false;

        sent += n;
    }

    return true;
}

QByteArray TestSocket::recvExact(SOCKET socket, int size)
{
    QByteArray data(size, Qt::Uninitialized);
    int received = 0;

    while (received < size) {
        const int n = recv(socket, data.data() + received, size - received, 0);
        if (n <= 0)
            return {};

        received += n;
    }

    return data;
}

QByteArray TestSocket::recvAll(SOCKET socket, int &error)
{
    QByteArray data;
    char buf[64 * 1024];

    error = 0;

    for (;;) {
        const int n = recv(socket, buf, sizeof(buf), 0);
        if (n == 0)
            break;

        if (n < 0) {
            error = WSAGetLastError();
            break;
        }

        data.append(buf, n);
    }

    return data;
}

bool TestSocket::sendTo(SOCKET socket, quint16 port, const QByteArray &data)
{
    SOCKADDR_STORAGE sa;
    const int saLen = ProxyRelayUtil::toSockAddr(QHostAddress::LocalHost, port, sa);

    return sendto(socket, data.constData(), int(data.size()), 0,
                   reinterpret_cast<const SOCKADDR *>(&sa), saLen)
            == data.size();
}

QByteArray TestSocket::recvDatagram(SOCKET socket)
{
    char buf[64 * 1024];

    const int n = recv(socket, buf, sizeof(buf), 0);
    if (n <= 0)
        return {};

    return QByteArray(buf, n);
}

FakeProxy::FakeProxy(const Options &options) : m_options(options) { }

FakeProxy::~FakeProxy()
{
    wait();

    ProxyRelayUtil::closeSocket(m_socket);
    ProxyRelayUtil::closeSocket(m_udpSocket);
}

ProxyServer FakeProxy::server(quint8 id) const
{
    ProxyServer proxy;
    proxy.type = m_options.type;
    proxy.id = id;
    proxy.port = m_port;
    proxy.host = "127.0.0.1";
    proxy.addresses = { QHostAddress::LocalHost };
    proxy.userName = m_options.userName;
    proxy.password = m_options.password;
    return proxy;
}

bool FakeProxy::start()
{
    m_socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (!ProxyRelayUtil::bindAddress(m_socket, QHostAddress::LocalHost) || listen(m_socket, 1) != 0)
        return false;

    m_port = ProxyRelayUtil::localPort(m_socket);

    m_thread = std::thread([this] { serve(); });

    return true;
}

void FakeProxy::wait()
{
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

bool FakeProxy::hasPendingConn() const
{
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(m_socket, &readSet);

    const timeval timeout = {};

    return select(0, &readSet, nullptr, nullptr, &timeout) > 0;
}

void FakeProxy::serve()
{
    for (int i = 0; i < m_options.connsCount; ++i) {
        serveConn();
    }
}

void FakeProxy::serveConn()
{
    // Don't hang without a connection
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(m_socket, &readSet);

    if (!waitRead(readSet))
        return;

    SOCKET socket = accept(m_socket, nullptr, nullptr);
    if (socket == INVALID_SOCKET)
        return;

    TestSocket::setTimeout(socket);

    if (m_options.silent || !handshake(socket)) {
        // The client closes it after handling the failure: wait() returns after that
        waitClose(socket);
    } else if (m_options.resetAfterHandshake) {
        ProxyRelayUtil::resetSocket(socket);
        return;
    } else if (m_udpSocket != INVALID_SOCKET) {
        udpEcho(socket);
    } else {
        serveTunnel(socket);
    }

    ProxyRelayUtil::closeSocket(socket);
}

bool FakeProxy::handshake(SOCKET socket)
{
    return (m_options.type == ProxyTypeHttp) ? httpHandshake(socket)
                                                     : socks5Handshake(socket);
}

void FakeProxy::waitClose(SOCKET socket)
{
    int error = 0;
    TestSocket::recvAll(socket, error);
}

bool FakeProxy::socks5Handshake(SOCKET socket)
{
    const QByteArray hello = TestSocket::recvExact(socket, 2);
    if (hello.isEmpty())
        return false;

    TestSocket::recvExact(socket, quint8(hello.at(1)));

    const bool isAuth = !m_options.userName.isEmpty();

    TestSocket::sendAll(socket, bytes({ 0x05, char(isAuth ? 0x02 : 0x00) }));

    if (isAuth && !socks5Auth(socket))
        return false;

    return socks5Connect(socket);
}

bool FakeProxy::socks5Auth(SOCKET socket)
{
    const QByteArray userSize = TestSocket::recvExact(socket, 2);
    const QByteArray userName = TestSocket::recvExact(socket, quint8(userSize.at(1)));
    const QByteArray passwordSize = TestSocket::recvExact(socket, 1);
    const QByteArray password = TestSocket::recvExact(socket, quint8(passwordSize.at(0)));

    const bool ok = (userName == m_options.userName && password == m_options.password);

    TestSocket::sendAll(socket, bytes({ 0x01, char(ok ? 0x00 : 0x01) }));

    return ok;
}

bool FakeProxy::socks5Connect(SOCKET socket)
{
    const QByteArray header = TestSocket::recvExact(socket, 4);
    if (header.isEmpty())
        return false;

    m_request = recvSocks5Address(socket, /*addressType=*/header.at(3));

    if (m_options.silentRequest)
        return false;

    const bool isUdp = (header.at(1) == socks5CommandUdpAssociate);
    const bool isFailedTarget =
            m_options.failedTarget.isEmpty() || m_request == m_options.failedTarget;
    const quint8 reply =
            isUdp ? m_options.udpReply : (isFailedTarget ? m_options.socks5Reply : quint8(0x00));

    if (reply != 0x00) {
        TestSocket::sendAll(socket, bytes({ 0x05, char(reply), 0x00, 0x01, 0, 0, 0, 0, 0, 0 }));
        return false;
    }

    if (isUdp) {
        return socks5UdpAssociate(socket);
    }

    return TestSocket::sendAll(
            socket, bytes({ 0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0 }) + m_options.greeting);
}

bool FakeProxy::socks5UdpAssociate(SOCKET socket)
{
    if (m_options.udpDomainBound) {
        return TestSocket::sendAll(
                socket, bytes({ 0x05, 0x00, 0x00, 0x03, 9 }) + "localhost" + bytes({ 0, 53 }));
    }

    m_udpSocket = TestSocket::bindUdp();
    if (m_udpSocket == INVALID_SOCKET)
        return false;

    const quint16 port = ProxyRelayUtil::localPort(m_udpSocket);

    // The unspecified address is of the control connection
    return TestSocket::sendAll(
            socket, bytes({ 0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, char(port >> 8), char(port) }));
}

bool FakeProxy::httpHandshake(SOCKET socket)
{
    while (!m_request.endsWith("\r\n\r\n")) {
        const QByteArray c = TestSocket::recvExact(socket, 1);
        if (c.isEmpty() || m_request.size() > httpHeadersMaxSize)
            return false;

        m_request += c;
    }

    const QByteArray credentials = m_options.userName + ':' + m_options.password;
    const bool ok = m_options.userName.isEmpty()
            || m_request.contains("Proxy-Authorization: Basic " + credentials.toBase64() + "\r\n");

    if (!ok) {
        TestSocket::sendAll(socket, "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n");
        return false;
    }

    const QByteArray reply = "HTTP/1.1 " + m_options.httpStatus + "\r\n\r\n";

    if (!m_options.httpStatus.startsWith('2')) {
        TestSocket::sendAll(socket, reply);
        return false;
    }

    return TestSocket::sendAll(socket, reply + m_options.greeting);
}

void FakeProxy::serveTunnel(SOCKET socket)
{
    echo(socket);
}

void FakeProxy::echo(SOCKET socket)
{
    char buf[64 * 1024];

    for (;;) {
        const int n = recv(socket, buf, sizeof(buf), 0);
        if (n <= 0)
            break;

        if (!TestSocket::sendAll(socket, QByteArray(buf, n)))
            return;
    }

    shutdown(socket, SD_SEND);
}

void FakeProxy::udpEcho(SOCKET socket)
{
    char buf[64 * 1024];

    for (;;) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(socket, &readSet);
        FD_SET(m_udpSocket, &readSet);

        if (!waitRead(readSet))
            break;

        // The association ends with its control connection
        if (FD_ISSET(socket, &readSet)) {
            m_udpAssocClosed = true;
            break;
        }

        SOCKADDR_STORAGE from;
        int fromLen = sizeof(from);

        const int n = recvfrom(
                m_udpSocket, buf, sizeof(buf), 0, reinterpret_cast<SOCKADDR *>(&from), &fromLen);
        if (n <= 0)
            break;

        udpEchoDatagram(QByteArray(buf, n), from, fromLen);
    }
}

void FakeProxy::udpEchoDatagram(
        const QByteArray &datagram, const SOCKADDR_STORAGE &from, int fromLen)
{
    const auto to = reinterpret_cast<const SOCKADDR *>(&from);

    ++m_udpDatagramsCount;

    if (m_udpHeader.isEmpty()) {
        m_udpHeader = datagram.left(socks5UdpHeaderIPv4Size);

        if (m_options.udpFragment) {
            const QByteArray fragment = bytes({ 0, 0, 0x01 }) + m_udpHeader.mid(3) + "fragment";

            sendto(m_udpSocket, fragment.constData(), int(fragment.size()), 0, to, fromLen);
        }
    }

    // The destination's header is the reply's source one
    sendto(m_udpSocket, datagram.constData(), int(datagram.size()), 0, to, fromLen);
}
