#pragma once

#include <googletest.h>

#include <proxy/proxyhandshake.h>
#include <proxy/socks5handshake.h>

class ProxyHandshakeTest : public Test
{
protected:
    static ProxyServer proxyServer(ProxyType type, const QByteArray &userName = {},
            const QByteArray &password = {})
    {
        ProxyServer proxy;
        proxy.type = type;
        proxy.id = 1;
        proxy.port = 1080;
        proxy.addresses = { QHostAddress::LocalHost };
        proxy.userName = userName;
        proxy.password = password;
        return proxy;
    }

    static ProxyTarget proxyTarget(const QString &address = "10.1.2.3", quint16 port = 443)
    {
        ProxyTarget target;
        target.address = QHostAddress(address);
        target.port = port;
        return target;
    }

    static QByteArray hex(const char *text) { return QByteArray::fromHex(text); }

    static int feed(ProxyHandshake &handshake, const QByteArray &data)
    {
        return handshake.processInput(data.constData(), data.size());
    }

    // Started, given the greeting without authentication and the request's reply
    static std::unique_ptr<ProxyHandshake> socks5Replied(
            std::unique_ptr<ProxyHandshake> handshake, const char *reply)
    {
        handshake->start();
        feed(*handshake, hex("0500"));
        feed(*handshake, hex(reply));
        return handshake;
    }
};

TEST_F(ProxyHandshakeTest, socks5NoAuth)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget());

    handshake->start();
    ASSERT_EQ(handshake->takeOutput(), hex("050100"));

    ASSERT_EQ(feed(*handshake, hex("0500")), 2);
    ASSERT_EQ(handshake->takeOutput(), hex("050100010a01020301bb"));
    ASSERT_FALSE(handshake->isDone());

    // The reply in pieces, then the tunnel's data
    ASSERT_EQ(feed(*handshake, hex("05000001")), 4);
    ASSERT_FALSE(handshake->isDone());

    ASSERT_EQ(feed(*handshake, hex("7f000001") + hex("1f90") + "data"), 6);
    ASSERT_TRUE(handshake->isDone());
    ASSERT_TRUE(handshake->takeOutput().isEmpty());
}

TEST_F(ProxyHandshakeTest, socks5IPv6Target)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeSocks5), proxyTarget("2001:db8::1", 80));

    handshake->start();
    handshake->takeOutput();

    feed(*handshake, hex("0500"));
    ASSERT_EQ(handshake->takeOutput(),
            hex("05010004") + hex("20010db8000000000000000000000001") + hex("0050"));

    // The domain address' reply
    ASSERT_EQ(feed(*handshake, hex("05000003") + hex("03") + "abc" + hex("0050")), 10);
    ASSERT_TRUE(handshake->isDone());
}

TEST_F(ProxyHandshakeTest, socks5Auth)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeSocks5, "user", "pass"), proxyTarget());

    handshake->start();
    ASSERT_EQ(handshake->takeOutput(), hex("05020002"));

    feed(*handshake, hex("0502"));
    ASSERT_EQ(handshake->takeOutput(), hex("01") + hex("04") + "user" + hex("04") + "pass");

    feed(*handshake, hex("0100"));
    ASSERT_EQ(handshake->takeOutput(), hex("050100010a01020301bb"));

    feed(*handshake, hex("05000001000000000000"));
    ASSERT_TRUE(handshake->isDone());
}

TEST_F(ProxyHandshakeTest, socks5AuthOnly)
{
    Socks5Handshake handshake(proxyServer(ProxyTypeSocks5, "user", "pass"), ProxyTarget(),
            Socks5Handshake::CommandNone);

    handshake.start();
    handshake.takeOutput();

    feed(handshake, hex("0502"));
    handshake.takeOutput();

    ASSERT_EQ(feed(handshake, hex("0100")), 2);
    ASSERT_TRUE(handshake.isDone());
    ASSERT_TRUE(handshake.takeOutput().isEmpty());
}

TEST_F(ProxyHandshakeTest, socks5TooLongPassword)
{
    // 128 two-byte characters
    const QByteArray password = QString(128, QChar(0xE9)).toUtf8();

    auto handshake =
            ProxyHandshake::create(proxyServer(ProxyTypeSocks5, "user", password), proxyTarget());

    handshake->start();

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_TRUE(handshake->takeOutput().isEmpty());
}

TEST_F(ProxyHandshakeTest, socks5EmptyPassword)
{
    auto handshake =
            ProxyHandshake::create(proxyServer(ProxyTypeSocks5, "user", {}), proxyTarget());

    handshake->start();

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_TRUE(handshake->takeOutput().isEmpty());
}

TEST_F(ProxyHandshakeTest, socks5AuthFailed)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeSocks5, "user", "pass"), proxyTarget());

    handshake->start();
    feed(*handshake, hex("0502"));
    feed(*handshake, hex("0101"));

    ASSERT_TRUE(handshake->isFailed());
}

TEST_F(ProxyHandshakeTest, socks5AuthBadVersion)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeSocks5, "user", "pass"), proxyTarget());

    handshake->start();
    feed(*handshake, hex("0502"));
    feed(*handshake, hex("0200"));

    ASSERT_TRUE(handshake->isFailed());
}

TEST_F(ProxyHandshakeTest, socks5AuthSocksVersion)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeSocks5, "user", "pass"), proxyTarget());

    handshake->start();
    feed(*handshake, hex("0502"));
    handshake->takeOutput();

    ASSERT_EQ(feed(*handshake, hex("0500")), 2);
    ASSERT_FALSE(handshake->isFailed());
    ASSERT_EQ(handshake->takeOutput(), hex("050100010a01020301bb"));
}

TEST_F(ProxyHandshakeTest, socks5NoAcceptableMethod)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget());

    handshake->start();
    feed(*handshake, hex("05ff"));

    ASSERT_TRUE(handshake->isFailed());
}

TEST_F(ProxyHandshakeTest, socks5ConnectRefused)
{
    const auto handshake = socks5Replied(
            ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget()),
            "05050001000000000000");

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_TRUE(handshake->isTargetFailed());
    ASSERT_EQ(handshake->errorString(), "Connection refused");
}

TEST_F(ProxyHandshakeTest, socks5ConnectTargetFailed)
{
    for (const char *reply :
            { "05030001000000000000", "05040001000000000000", "05060001000000000000" }) {
        const auto handshake = socks5Replied(
                ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget()), reply);

        ASSERT_TRUE(handshake->isFailed());
        ASSERT_TRUE(handshake->isTargetFailed()) << reply;
    }
}

TEST_F(ProxyHandshakeTest, socks5ConnectFailure)
{
    const auto handshake = socks5Replied(
            ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget()),
            "05010001000000000000");

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_FALSE(handshake->isTargetFailed());
}

TEST_F(ProxyHandshakeTest, socks5ConnectBadReserved)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget());

    handshake->start();
    feed(*handshake, hex("0500"));
    feed(*handshake, hex("05000101000000000000"));

    ASSERT_TRUE(handshake->isFailed());
}

TEST_F(ProxyHandshakeTest, socks5UdpAssociate)
{
    Socks5Handshake handshake(proxyServer(ProxyTypeSocks5), proxyTarget("0.0.0.0", 0),
            Socks5Handshake::CommandUdpAssociate);

    handshake.start();
    handshake.takeOutput();

    feed(handshake, hex("0500"));
    ASSERT_EQ(handshake.takeOutput(), hex("05030001000000000000"));

    ASSERT_EQ(feed(handshake, hex("050000017f000001") + hex("04d2")), 10);
    ASSERT_TRUE(handshake.isDone());
    ASSERT_EQ(handshake.bound().address, QHostAddress::LocalHost);
    ASSERT_EQ(handshake.bound().port, 1234);
}

TEST_F(ProxyHandshakeTest, socks5UdpAssociateRefused)
{
    const auto handshake = socks5Replied(
            Socks5Handshake::createUdpAssociate(proxyServer(ProxyTypeSocks5)),
            "05070001000000000000");

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_TRUE(handshake->isUdpRefused());
    ASSERT_EQ(handshake->errorString(), "Command not supported");
}

TEST_F(ProxyHandshakeTest, socks5UdpAssociateConnectionRefused)
{
    const auto handshake = socks5Replied(
            Socks5Handshake::createUdpAssociate(proxyServer(ProxyTypeSocks5)),
            "05050001000000000000");

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_FALSE(handshake->isTargetFailed());
    ASSERT_FALSE(handshake->isUdpRefused());
}

TEST_F(ProxyHandshakeTest, socks5BoundIPv6)
{
    Socks5Handshake handshake(proxyServer(ProxyTypeSocks5), proxyTarget());

    handshake.start();
    feed(handshake, hex("0500"));

    feed(handshake, hex("05000004") + hex("20010db8000000000000000000000001"));
    ASSERT_FALSE(handshake.isDone());

    feed(handshake, hex("0050"));
    ASSERT_TRUE(handshake.isDone());
    ASSERT_EQ(handshake.bound().address, QHostAddress("2001:db8::1"));
    ASSERT_EQ(handshake.bound().port, 80);
}

TEST_F(ProxyHandshakeTest, socks5BadAddressType)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeSocks5), proxyTarget());

    handshake->start();
    feed(*handshake, hex("0500"));
    feed(*handshake, hex("0500000200"));

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_EQ(handshake->errorString(), "Unknown SOCKS5 address type");
}

TEST_F(ProxyHandshakeTest, socks5ReadDomainAddress)
{
    const QByteArray data = hex("03") + hex("03") + "abc" + hex("0050");

    ProxyTarget target;
    ASSERT_EQ(Socks5Handshake::readAddress(data.constData(), data.size() - 1, target), 0);
    ASSERT_EQ(Socks5Handshake::readAddress(data.constData(), data.size(), target), 7);
    ASSERT_EQ(target.hostName, "abc");
    ASSERT_EQ(target.port, 80);

    char address[Socks5Handshake::addressMaxSize];
    const int addressSize = Socks5Handshake::writeAddress(target, address);
    ASSERT_EQ(QByteArray(address, addressSize), data);
}

TEST_F(ProxyHandshakeTest, socks5UdpHeader)
{
    char headerData[Socks5Handshake::udpHeaderMaxSize];
    const int headerSize = Socks5Handshake::writeUdpHeader(proxyTarget(), headerData);

    const QByteArray header(headerData, headerSize);
    ASSERT_EQ(header, hex("000000010a01020301bb"));

    const QByteArray data = header + "ping";

    ProxyTarget target;
    ASSERT_EQ(Socks5Handshake::readUdpHeader(data.constData(), data.size(), target), 10);
    ASSERT_EQ(target.address, QHostAddress("10.1.2.3"));
    ASSERT_EQ(target.port, 443);

    ASSERT_EQ(Socks5Handshake::readUdpHeader(data.constData(), 9, target), -1);
}

TEST_F(ProxyHandshakeTest, socks5UdpFragment)
{
    const QByteArray data = hex("000001010a01020301bb") + "ping";

    ProxyTarget target;
    ASSERT_EQ(Socks5Handshake::readUdpHeader(data.constData(), data.size(), target), -1);
}

TEST_F(ProxyHandshakeTest, httpConnectAuth)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeHttp, "user", "pass"), proxyTarget());

    handshake->start();
    ASSERT_EQ(handshake->takeOutput(),
            "CONNECT 10.1.2.3:443 HTTP/1.1\r\n"
            "Host: 10.1.2.3:443\r\n"
            "Proxy-Authorization: Basic dXNlcjpwYXNz\r\n"
            "\r\n");

    ASSERT_EQ(feed(*handshake, "HTTP/1.1 200 Connection established\r\n"), 37);
    ASSERT_FALSE(handshake->isDone());

    ASSERT_EQ(feed(*handshake, "Via: x\r\n\r\ndata"), 10);
    ASSERT_TRUE(handshake->isDone());
}

TEST_F(ProxyHandshakeTest, httpConnectInterimReply)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeHttp), proxyTarget());

    handshake->start();
    handshake->takeOutput();

    const QByteArray interim = "HTTP/1.1 100 Continue\r\n\r\n";
    const QByteArray reply = "HTTP/1.1 200 OK\r\n\r\n";

    ASSERT_EQ(feed(*handshake, interim + reply + "data"), interim.size() + reply.size());
    ASSERT_TRUE(handshake->isDone());
}

TEST_F(ProxyHandshakeTest, httpConnectIPv6)
{
    auto handshake = ProxyHandshake::create(
            proxyServer(ProxyTypeHttp), proxyTarget("2001:db8::1", 80));

    handshake->start();
    ASSERT_TRUE(handshake->takeOutput().startsWith("CONNECT [2001:db8::1]:80 HTTP/1.1\r\n"));
}

TEST_F(ProxyHandshakeTest, httpConnectRejected)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeHttp), proxyTarget());

    handshake->start();
    feed(*handshake, "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n");

    ASSERT_TRUE(handshake->isFailed());
    ASSERT_FALSE(handshake->isTargetFailed());
}

TEST_F(ProxyHandshakeTest, httpConnectTargetFailed)
{
    for (const char *status : { "502 Bad Gateway", "503 Service Unavailable", "504 Timeout" }) {
        auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeHttp), proxyTarget());

        handshake->start();
        feed(*handshake, QByteArray("HTTP/1.1 ") + status + "\r\n\r\n");

        ASSERT_TRUE(handshake->isFailed());
        ASSERT_TRUE(handshake->isTargetFailed()) << status;
    }
}

TEST_F(ProxyHandshakeTest, httpConnectBadStatusCode)
{
    auto handshake = ProxyHandshake::create(proxyServer(ProxyTypeHttp), proxyTarget());

    handshake->start();
    feed(*handshake, "HTTP/1.1 2xy OK\r\n\r\n");

    ASSERT_TRUE(handshake->isFailed());
}
