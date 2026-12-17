#pragma once

#include <QSignalSpy>

#include <googletest.h>

#include <proxy/proxycheck.h>

#include "fakeproxy.h"

class ProxyCheckTest : public Test
{
protected:
    // Returns the check's result
    bool check(const ProxyServer &proxy, bool checkUdp = false)
    {
        QSignalSpy spy(&m_proxyCheck, &ProxyCheck::finished);

        m_proxyCheck.start(proxy, checkUdp);

        if (spy.isEmpty() && !spy.wait(10 * 1000))
            return false;

        return spy.at(0).at(0).toBool();
    }

protected:
    ProxyCheck m_proxyCheck;
};

TEST_F(ProxyCheckTest, socks5Auth)
{
    FakeProxy fakeProxy({ .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_TRUE(check(fakeProxy.server()));
    ASSERT_FALSE(m_proxyCheck.isChecking());
    ASSERT_TRUE(m_proxyCheck.isTargetConnected());
    ASSERT_GE(m_proxyCheck.latencyMsec(), 0);
    ASSERT_LT(m_proxyCheck.latencyMsec(), 10 * 1000);

    fakeProxy.wait();
    ASSERT_EQ(fakeProxy.request(),
            QByteArray::fromHex("0b") + "example.com" + QByteArray::fromHex("01bb"));
}

TEST_F(ProxyCheckTest, socks5TargetFailed)
{
    FakeProxy fakeProxy({ .socks5Reply = 0x04 });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_FALSE(check(fakeProxy.server()));
    ASSERT_EQ(m_proxyCheck.errorMessage(), "Target error: Host unreachable");
}

TEST_F(ProxyCheckTest, socks5TargetFailedUdp)
{
    FakeProxy fakeProxy({ .socks5Reply = 0x04 });
    ASSERT_TRUE(fakeProxy.start());

    // No UDP association after the failed CONNECT
    ASSERT_FALSE(check(fakeProxy.server(), /*checkUdp=*/true));
    ASSERT_FALSE(m_proxyCheck.isTargetConnected());
    ASSERT_EQ(m_proxyCheck.errorMessage(), "Target error: Host unreachable");
}

TEST_F(ProxyCheckTest, socks5TargetSilent)
{
    FakeProxy fakeProxy({ .silentRequest = true });
    ASSERT_TRUE(fakeProxy.start());

    m_proxyCheck.setTimeout(100);

    ASSERT_FALSE(check(fakeProxy.server()));
    ASSERT_EQ(m_proxyCheck.errorMessage(), "Target error: Connection timeout");
}

TEST_F(ProxyCheckTest, socks5WrongPassword)
{
    FakeProxy fakeProxy({ .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    ProxyServer proxy = fakeProxy.server();
    proxy.password = "wrong";

    ASSERT_FALSE(check(proxy));
    ASSERT_EQ(m_proxyCheck.errorMessage(), "SOCKS5 authentication failed");
    ASSERT_FALSE(m_proxyCheck.isUdpRefused());
}

TEST_F(ProxyCheckTest, socks5Udp)
{
    // The CONNECT, then the UDP association
    FakeProxy fakeProxy({ .connsCount = 2 });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_TRUE(check(fakeProxy.server(), /*checkUdp=*/true));

    fakeProxy.wait();
    ASSERT_EQ(fakeProxy.request(), QByteArray::fromHex("000000000000"));
    ASSERT_TRUE(fakeProxy.udpAssocClosed());
}

TEST_F(ProxyCheckTest, socks5UdpRefused)
{
    FakeProxy fakeProxy({ .connsCount = 2, .udpReply = 0x07 });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_FALSE(check(fakeProxy.server(), /*checkUdp=*/true));
    ASSERT_TRUE(m_proxyCheck.isTargetConnected());
    ASSERT_TRUE(m_proxyCheck.isUdpRefused());
    ASSERT_EQ(m_proxyCheck.errorMessage(), "UDP association: Command not supported");
}

TEST_F(ProxyCheckTest, socks5UdpFailed)
{
    FakeProxy fakeProxy({ .connsCount = 2, .udpReply = 0x02 });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_FALSE(check(fakeProxy.server(), /*checkUdp=*/true));
    ASSERT_TRUE(m_proxyCheck.isTargetConnected());
    ASSERT_FALSE(m_proxyCheck.isUdpRefused());
    ASSERT_TRUE(m_proxyCheck.errorMessage().startsWith("UDP association: "));
}

TEST_F(ProxyCheckTest, httpConnect)
{
    FakeProxy fakeProxy({ .type = ProxyTypeHttp, .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    // Of the SOCKS5 proxy only
    ASSERT_TRUE(check(fakeProxy.server(), /*checkUdp=*/true));

    fakeProxy.wait();
    ASSERT_TRUE(fakeProxy.request().startsWith("CONNECT example.com:443 HTTP/1.1\r\n"));
}

TEST_F(ProxyCheckTest, httpTargetFailed)
{
    FakeProxy fakeProxy({ .type = ProxyTypeHttp, .httpStatus = "502 Bad Gateway" });
    ASSERT_TRUE(fakeProxy.start());

    ASSERT_FALSE(check(fakeProxy.server()));
    ASSERT_EQ(m_proxyCheck.errorMessage(),
            "Target error: HTTP proxy reply: HTTP/1.1 502 Bad Gateway");
}

TEST_F(ProxyCheckTest, refused)
{
    ProxyServer proxy;
    proxy.port = 1;
    proxy.host = "127.0.0.1";

    ASSERT_FALSE(check(proxy));
    ASSERT_TRUE(m_proxyCheck.errorMessage().startsWith("Proxy connection error: "));
}
