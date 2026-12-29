#pragma once

#include <googletest.h>

#include <atomic>

#include <proxy/proxyrelay.h>
#include <proxy/proxyrelayutil.h>

#include "fakeproxy.h"

namespace {

class TestProxyRelay : public ProxyRelay
{
public:
    // Fails the accept sockets' creations by their numbers, from 1
    void setFailedAcceptSockets(const QList<int> &numbers) { m_failedAcceptSockets = numbers; }

    qintptr createAcceptSocket(int family) const override
    {
        if (m_failedAcceptSockets.contains(++m_acceptSocketsCount)) {
            WSASetLastError(WSAENOBUFS);
            return qintptr(INVALID_SOCKET);
        }

        return ProxyRelay::createAcceptSocket(family);
    }

    void setRedirectProxyId(quint8 proxyId) { m_redirectProxyId = proxyId; }

    // The next datagrams' proxies, then the redirect's one
    void setDatagramProxyIds(const QList<quint8> &proxyIds) { m_datagramProxyIds = proxyIds; }

    bool queryRedirect(qintptr socket, ProxyRedirect &redirect) const override
    {
        Q_UNUSED(socket);

        redirect.proxyId = m_redirectProxyId;
        redirect.processId = 1234;
        redirect.target.address = QHostAddress("10.1.2.3");
        redirect.target.port = 443;
        return true;
    }

    bool datagramRedirect(
            const char *control, int controlSize, ProxyRedirect &redirect) const override
    {
        Q_UNUSED(control);
        Q_UNUSED(controlSize);

        if (!queryRedirect(qintptr(INVALID_SOCKET), redirect))
            return false;

        if (!m_datagramProxyIds.isEmpty()) {
            redirect.proxyId = m_datagramProxyIds.takeFirst();
        }

        return true;
    }

private:
    quint8 m_redirectProxyId = 1;

    mutable int m_acceptSocketsCount = 0;

    QList<int> m_failedAcceptSockets;

    mutable QList<quint8> m_datagramProxyIds;
};

}

class ProxyRelayTest : public Test
{
protected:
    void TearDown() override
    {
        ProxyRelayUtil::closeSocket(m_client);
        ProxyRelayUtil::closeSocket(m_udpClient);
        m_relay.stop();
    }

    void startRelay(const ProxyServer &proxy)
    {
        m_relay.setProxies({ proxy });

        ASSERT_TRUE(m_relay.listen(/*isIPv6=*/false, /*isUdp=*/false));
        ASSERT_TRUE(m_relay.start());

        connectClient();
    }

    void connectClient()
    {
        ProxyRelayUtil::closeSocket(m_client);

        m_client = TestSocket::connectTo(m_relay.listenPort(/*isIPv6=*/false, /*isUdp=*/false));
        ASSERT_NE(m_client, INVALID_SOCKET);
    }

    // Starts the silent proxy and shortens the relay's handshake timeout
    void startSilentProxy(FakeProxy &fakeProxy)
    {
        ASSERT_TRUE(fakeProxy.start());

        m_relay.setHandshakeTimeout(100);
    }

    void startUdpRelay(const ProxyServer &proxy)
    {
        m_relay.setProxies({ proxy });

        ASSERT_TRUE(m_relay.listen(/*isIPv6=*/false, /*isUdp=*/true));
        ASSERT_TRUE(m_relay.start());

        m_udpClient = TestSocket::bindUdp();
        ASSERT_NE(m_udpClient, INVALID_SOCKET);
    }

    void sendUdp(const QByteArray &data)
    {
        ASSERT_TRUE(TestSocket::sendTo(
                m_udpClient, m_relay.listenPort(/*isIPv6=*/false, /*isUdp=*/true), data));
    }

    void checkUdpEcho(const QByteArray &data)
    {
        sendUdp(data);
        ASSERT_EQ(TestSocket::recvDatagram(m_udpClient), data);
    }

    // Sends the data, half-closes, receives the echo till its end
    QByteArray echo(const QByteArray &data, int &error)
    {
        std::thread sender([&] {
            TestSocket::sendAll(m_client, data);
            shutdown(m_client, SD_SEND);
        });

        const QByteArray received = TestSocket::recvAll(m_client, error);

        sender.join();

        return received;
    }

    // Of the open tunnel
    void checkPing()
    {
        ASSERT_TRUE(TestSocket::sendAll(m_client, "ping"));
        ASSERT_EQ(TestSocket::recvExact(m_client, 4), "ping");
    }

    void checkEcho(const QByteArray &prefix = {})
    {
        int error = -1;
        ASSERT_EQ(echo("ping", error), prefix + "ping");
        ASSERT_EQ(error, 0);
    }

    void checkReset()
    {
        int error = -1;
        TestSocket::recvAll(m_client, error);
        ASSERT_EQ(error, WSAECONNRESET);
    }

    void checkClosedPortReset(quint8 proxyId)
    {
        ProxyServer proxy;
        proxy.id = proxyId;
        proxy.port = 1;
        proxy.addresses = { QHostAddress::LocalHost };

        startRelay(proxy);
        checkReset();
    }

    // The TCP listener added to the relay running with the UDP one
    void checkListenRunning()
    {
        FakeProxy fakeProxy({});
        ASSERT_TRUE(fakeProxy.start());

        startUdpRelay(fakeProxy.server());

        ASSERT_TRUE(m_relay.listen(/*isIPv6=*/false, /*isUdp=*/false));
        ASSERT_FALSE(m_relay.listen(/*isIPv6=*/false, /*isUdp=*/false));

        connectClient();
        checkEcho();
    }

    // Empty when none
    ProxyRelayProxyState takeProxyState(quint8 proxyId = 1)
    {
        for (const ProxyRelayProxyState &state : m_relay.takeProxyStates()) {
            if (state.proxyId == proxyId)
                return state;
        }
        return {};
    }

    void checkProxyFailed(const QString &errorMessage)
    {
        const ProxyRelayProxyState state = takeProxyState();
        ASSERT_TRUE(state.failed);
        ASSERT_GT(state.errorTime, 0);
        ASSERT_EQ(state.errorMessage, errorMessage);
        ASSERT_EQ(state.tunnelsCount, 0);
    }

    void checkTargetFailed(const QString &errorMessage)
    {
        const ProxyRelayProxyState state = takeProxyState();
        ASSERT_FALSE(state.failed);
        ASSERT_GT(state.errorTime, 0);
        ASSERT_EQ(state.errorMessage, "Target error: " + errorMessage);
        ASSERT_EQ(state.tunnelsCount, 0);
    }

protected:
    SOCKET m_client = INVALID_SOCKET;
    SOCKET m_udpClient = INVALID_SOCKET;

    TestProxyRelay m_relay;
};

TEST_F(ProxyRelayTest, socks5Echo)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkEcho();

    fakeProxy.wait();
    ASSERT_EQ(fakeProxy.request(), QByteArray::fromHex("0a01020301bb"));
}

TEST_F(ProxyRelayTest, socks5Auth)
{
    FakeProxy fakeProxy({ .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkEcho();
}

TEST_F(ProxyRelayTest, socks5WrongPassword)
{
    FakeProxy fakeProxy({ .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    ProxyServer proxy = fakeProxy.server();
    proxy.password = "wrong";

    startRelay(proxy);
    checkReset();

    checkProxyFailed("SOCKS5 authentication failed");

    // The error of the old server
    m_relay.setProxies({ fakeProxy.server() });
    ASSERT_TRUE(m_relay.takeProxyStates().isEmpty());
}

TEST_F(ProxyRelayTest, socks5TargetFailed)
{
    FakeProxy fakeProxy({ .socks5Reply = 0x05 });
    ASSERT_TRUE(fakeProxy.start());

    // The proxy's reply clears its failure
    m_relay.proxyConnFailed(1, "Proxy handshake timeout");

    startRelay(fakeProxy.server());
    checkReset();

    checkTargetFailed("Connection refused");
}

TEST_F(ProxyRelayTest, socks5Failure)
{
    FakeProxy fakeProxy({ .socks5Reply = 0x01 });
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkReset();

    checkProxyFailed("General SOCKS server failure");
}

TEST_F(ProxyRelayTest, proxyStates)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    std::atomic<int> changedCount = 0;
    m_relay.setProxyStatesChangedHandler([&] { ++changedCount; });

    startRelay(fakeProxy.server());
    checkPing();

    ASSERT_EQ(changedCount, 1);

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_EQ(state.proxyId, 1);
    ASSERT_FALSE(state.failed);
    ASSERT_EQ(state.errorTime, 0);
    ASSERT_EQ(state.tunnelsCount, 1);
    ASSERT_EQ(state.udpAssocsCount, 0);

    // Closes the tunnel
    m_relay.stop();
    fakeProxy.wait();

    ASSERT_EQ(changedCount, 2);
    ASSERT_TRUE(m_relay.takeProxyStates().isEmpty());
}

TEST_F(ProxyRelayTest, proxyLooped)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    const ProxyServer proxy = fakeProxy.server();

    m_relay.setProcessListeningFunc(
            [&](quint32 processId, const QHostAddress &address, quint16 port) {
                return processId == 1234 && address == QHostAddress(QHostAddress::LocalHost)
                        && port == proxy.port;
            });

    // The proxy's own program
    startRelay(proxy);
    checkReset();
    checkProxyFailed("The proxy's own program (PID 1234) is proxied by it:"
                     " select \"No Proxy\" for it");

    // The error stays by another program's tunnel
    m_relay.proxyTunnelStarted(1, /*isUdp=*/false);

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_TRUE(state.failed);
    ASSERT_EQ(state.tunnelsCount, 1);

    // ... and by its target's failure
    m_relay.proxyTargetFailed(1, "error");
    ASSERT_EQ(takeProxyState().errorMessage, state.errorMessage);

    m_relay.clearProxyErrors(1);
    ASSERT_FALSE(takeProxyState().failed);

    m_relay.proxyTunnelClosed(1, /*isUdp=*/false);
}

TEST_F(ProxyRelayTest, udpProxyLooped)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    m_relay.setProcessListeningFunc([](quint32, const QHostAddress &, quint16) { return true; });

    HANDLE changedEvent = CreateEventW(nullptr, /*manualReset=*/TRUE, FALSE, nullptr);
    m_relay.setProxyStatesChangedHandler([&] { SetEvent(changedEvent); });

    startUdpRelay(fakeProxy.server());
    sendUdp("ping");

    ASSERT_EQ(WaitForSingleObject(changedEvent, 5000), WAIT_OBJECT_0);

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_TRUE(state.failed);
    ASSERT_TRUE(state.looped);
    ASSERT_EQ(state.udpAssocsCount, 0);

    m_relay.stop();
    CloseHandle(changedEvent);
}

TEST_F(ProxyRelayTest, httpAuthGreeting)
{
    FakeProxy fakeProxy({ .type = ProxyTypeHttp,
            .userName = "user",
            .password = "pass",
            .greeting = "hello:" });
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkEcho("hello:");

    fakeProxy.wait();
    ASSERT_TRUE(fakeProxy.request().startsWith("CONNECT 10.1.2.3:443 HTTP/1.1\r\n"));
}

TEST_F(ProxyRelayTest, httpRejected)
{
    FakeProxy fakeProxy({ .type = ProxyTypeHttp, .userName = "user" });
    ASSERT_TRUE(fakeProxy.start());

    ProxyServer proxy = fakeProxy.server();
    proxy.userName.clear();

    startRelay(proxy);
    checkReset();
}

TEST_F(ProxyRelayTest, httpTargetFailed)
{
    FakeProxy fakeProxy({ .type = ProxyTypeHttp, .httpStatus = "502 Bad Gateway" });
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkReset();

    checkTargetFailed("HTTP proxy reply: HTTP/1.1 502 Bad Gateway");
}

TEST_F(ProxyRelayTest, proxyReset)
{
    FakeProxy fakeProxy({ .resetAfterHandshake = true });
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkReset();
}

TEST_F(ProxyRelayTest, proxyChanged)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    ProxyServer proxy = fakeProxy.server();

    startRelay(proxy);
    checkPing();

    // The same server's refreshed addresses keep the tunnel
    proxy.addresses.append(QHostAddress("127.0.0.2"));
    m_relay.setProxies({ proxy });
    checkPing();

    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    m_relay.setProxies({ nextFakeProxy.server() });
    checkReset();
    fakeProxy.wait();

    // A new tunnel goes to the new server
    connectClient();
    checkEcho();
    nextFakeProxy.wait();
}

TEST_F(ProxyRelayTest, proxySilent)
{
    FakeProxy fakeProxy({ .silent = true });
    startSilentProxy(fakeProxy);

    startRelay(fakeProxy.server());
    checkReset();

    checkProxyFailed("Proxy handshake timeout");
}

TEST_F(ProxyRelayTest, targetSilent)
{
    FakeProxy fakeProxy({ .silentRequest = true });
    startSilentProxy(fakeProxy);

    startRelay(fakeProxy.server());
    checkReset();
    fakeProxy.wait();

    checkTargetFailed("Connection timeout");
}

TEST_F(ProxyRelayTest, proxyNextAddress)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    // Nothing listens on 127.0.0.2
    ProxyServer proxy = fakeProxy.server();
    proxy.addresses = { QHostAddress("127.0.0.2"), QHostAddress::LocalHost };

    startRelay(proxy);
    checkEcho();
}

TEST_F(ProxyRelayTest, proxyRefused)
{
    checkClosedPortReset(/*proxyId=*/1);

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_TRUE(state.failed);
    ASSERT_TRUE(state.errorMessage.startsWith("Proxy connection error: "));
}

TEST_F(ProxyRelayTest, proxyNotFound)
{
    checkClosedPortReset(/*proxyId=*/2);

    ASSERT_TRUE(m_relay.takeProxyStates().isEmpty());
}

TEST_F(ProxyRelayTest, acceptRetry)
{
    // 3 of 4 accepts aren't posted on start, the 4th isn't re-posted after its connection
    m_relay.setFailedAcceptSockets({ 1, 2, 3, 5 });

    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());
    checkEcho();

    // The next connection waits for the retried accepts
    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    m_relay.setProxies({ nextFakeProxy.server() });

    connectClient();
    checkEcho();
}

TEST_F(ProxyRelayTest, largeTransfer)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    startRelay(fakeProxy.server());

    QByteArray data(4 * 1024 * 1024, Qt::Uninitialized);
    for (int i = 0; i < data.size(); ++i) {
        data[i] = char(i * 7 + i / 251);
    }

    int error = -1;
    const QByteArray received = echo(data, error);

    ASSERT_EQ(error, 0);
    ASSERT_EQ(received.size(), data.size());
    ASSERT_TRUE(received == data);
}

TEST_F(ProxyRelayTest, udpEcho)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    startUdpRelay(fakeProxy.server());

    // The second datagram goes through the same association
    checkUdpEcho("ping");
    checkUdpEcho("pong");

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_EQ(state.tunnelsCount, 0);
    ASSERT_EQ(state.udpAssocsCount, 1);

    // Closes the association's control connection
    m_relay.stop();
    fakeProxy.wait();

    ASSERT_EQ(fakeProxy.request(), QByteArray::fromHex("000000000000"));
    ASSERT_EQ(fakeProxy.udpHeader(), QByteArray::fromHex("000000010a01020301bb"));
}

TEST_F(ProxyRelayTest, udpAssocEvicted)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    m_relay.setUdpAssocsMaxCount(1);

    startUdpRelay(fakeProxy.server());
    checkUdpEcho("ping");

    // Another client's association closes the least recently active one
    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    // Another proxy: the first one's change would close its association too
    m_relay.setProxies({ fakeProxy.server(), nextFakeProxy.server(/*id=*/2) });
    m_relay.setRedirectProxyId(2);

    SOCKET firstClient = std::exchange(m_udpClient, TestSocket::bindUdp());
    ProxyRelayUtil::closeSocket(firstClient);
    ASSERT_NE(m_udpClient, INVALID_SOCKET);

    checkUdpEcho("pong");

    fakeProxy.wait();
    ASSERT_TRUE(fakeProxy.udpAssocClosed());

    m_relay.stop();
}

TEST_F(ProxyRelayTest, udpProxyChanged)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    startUdpRelay(fakeProxy.server());
    checkUdpEcho("ping");

    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    m_relay.setProxies({ nextFakeProxy.server() });

    fakeProxy.wait();
    ASSERT_TRUE(fakeProxy.udpAssocClosed());

    // A new association goes to the new server
    checkUdpEcho("pong");

    m_relay.stop();
    nextFakeProxy.wait();
    ASSERT_TRUE(nextFakeProxy.udpAssocClosed());
}

TEST_F(ProxyRelayTest, udpFragmentDropped)
{
    FakeProxy fakeProxy({ .udpFragment = true });
    ASSERT_TRUE(fakeProxy.start());

    startUdpRelay(fakeProxy.server());

    // The fragment is sent before the first echo
    checkUdpEcho("ping");
    checkUdpEcho("pong");

    m_relay.stop();
    fakeProxy.wait();

    // Through the same association
    ASSERT_EQ(fakeProxy.udpDatagramsCount(), 2);
}

TEST_F(ProxyRelayTest, udpProxyWithoutUdp)
{
    FakeProxy fakeProxy({});
    ASSERT_TRUE(fakeProxy.start());

    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    // Of the SOCKS5 server: its datagram must not reach it
    ProxyServer httpProxy = fakeProxy.server();
    httpProxy.type = ProxyTypeHttp;

    startUdpRelay(httpProxy);

    m_relay.setProxies({ httpProxy, nextFakeProxy.server(/*id=*/2) });
    m_relay.setDatagramProxyIds({ 1, 2 });

    // The datagrams are relayed in order: the dropped one's echo would be received first
    sendUdp("dropped");
    checkUdpEcho("ping");

    // The server is free for its SOCKS5 proxy
    m_relay.setProxies({ fakeProxy.server(), nextFakeProxy.server(/*id=*/2) });
    checkUdpEcho("pong");

    m_relay.stop();
    fakeProxy.wait();
    nextFakeProxy.wait();

    ASSERT_EQ(fakeProxy.udpDatagramsCount(), 1);
}

TEST_F(ProxyRelayTest, udpDomainBoundRefused)
{
    FakeProxy fakeProxy({ .udpDomainBound = true });
    ASSERT_TRUE(fakeProxy.start());

    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    startUdpRelay(fakeProxy.server());

    m_relay.setProxies({ fakeProxy.server(), nextFakeProxy.server(/*id=*/2) });
    m_relay.setDatagramProxyIds({ 1, 1, 2 });

    // The association without a UDP relay closes its control connection
    sendUdp("refused");
    fakeProxy.wait();

    // The datagrams are relayed in order: the refused association's one is dropped
    sendUdp("dropped");
    checkUdpEcho("ping");

    ASSERT_FALSE(fakeProxy.hasPendingConn());

    m_relay.stop();
    nextFakeProxy.wait();
}

TEST_F(ProxyRelayTest, udpRefused)
{
    FakeProxy fakeProxy({ .udpReply = 0x07 });
    ASSERT_TRUE(fakeProxy.start());

    FakeProxy nextFakeProxy({});
    ASSERT_TRUE(nextFakeProxy.start());

    startUdpRelay(fakeProxy.server());

    m_relay.setProxies({ fakeProxy.server(), nextFakeProxy.server(/*id=*/2) });
    m_relay.setDatagramProxyIds({ 1, 1, 2 });

    sendUdp("refused");
    fakeProxy.wait();

    // Another client's datagram doesn't open the proxy's association
    SOCKET firstClient = std::exchange(m_udpClient, TestSocket::bindUdp());
    ProxyRelayUtil::closeSocket(firstClient);
    ASSERT_NE(m_udpClient, INVALID_SOCKET);

    // The datagrams are relayed in order: the refusing proxy's one is dropped
    sendUdp("dropped");
    checkUdpEcho("ping");

    ASSERT_FALSE(fakeProxy.hasPendingConn());

    const ProxyRelayProxyState state = takeProxyState();
    ASSERT_TRUE(state.udpRefused);
    ASSERT_FALSE(state.failed);
    ASSERT_EQ(state.errorTime, 0);

    // The refusal of the old server
    FakeProxy udpFakeProxy({});
    ASSERT_TRUE(udpFakeProxy.start());

    m_relay.setProxies({ udpFakeProxy.server(), nextFakeProxy.server(/*id=*/2) });
    ASSERT_FALSE(takeProxyState().udpRefused);

    checkUdpEcho("pong");

    m_relay.stop();
    nextFakeProxy.wait();
    udpFakeProxy.wait();
    ASSERT_EQ(udpFakeProxy.udpDatagramsCount(), 1);
}

TEST_F(ProxyRelayTest, udpTargetFailureCode)
{
    FakeProxy fakeProxy({ .udpReply = 0x05 });
    ASSERT_TRUE(fakeProxy.start());

    startUdpRelay(fakeProxy.server());

    sendUdp("refused");
    fakeProxy.wait();

    // The UDP association's target is any address
    checkProxyFailed("Connection refused");
    ASSERT_FALSE(m_relay.isProxyUdpRefused(1));
}

TEST_F(ProxyRelayTest, udpSilentReply)
{
    FakeProxy fakeProxy({ .silentRequest = true });
    startSilentProxy(fakeProxy);

    startUdpRelay(fakeProxy.server());

    sendUdp("silent");
    fakeProxy.wait();

    // The UDP association's target is any address
    checkProxyFailed("Proxy handshake timeout");
}

TEST_F(ProxyRelayTest, clearProxyErrors)
{
    m_relay.proxyUdpRefused(1);
    m_relay.proxyConnFailed(2, "Proxy closed the connection");
    ASSERT_TRUE(m_relay.isProxyUdpRefused(1));

    // The saved proxy
    m_relay.clearProxyErrors(1);
    ASSERT_FALSE(m_relay.isProxyUdpRefused(1));
    ASSERT_TRUE(takeProxyState(1).isEmpty());
    ASSERT_TRUE(takeProxyState(2).failed);

    // The stopped relay
    m_relay.clearProxiesErrors();
    ASSERT_TRUE(m_relay.takeProxyStates().isEmpty());
}

TEST_F(ProxyRelayTest, listenRunning)
{
    checkListenRunning();
}

TEST_F(ProxyRelayTest, listenRunningRetry)
{
    // No accept of the added listener is posted on its start: the connection waits for the
    // retried ones
    m_relay.setFailedAcceptSockets({ 1, 2, 3, 4 });

    checkListenRunning();
}

TEST(ProxyRelayUtilTest, linkLocalScopeId)
{
    SOCKADDR_STORAGE sa;
    ASSERT_EQ(ProxyRelayUtil::toSockAddr(QHostAddress("fe80::1%5"), 1080, sa),
            int(sizeof(SOCKADDR_IN6)));

    const auto sin6 = reinterpret_cast<const SOCKADDR_IN6 *>(&sa);
    ASSERT_EQ(sin6->sin6_scope_id, 5);
}
