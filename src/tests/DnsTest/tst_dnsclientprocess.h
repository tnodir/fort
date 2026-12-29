#pragma once

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QUdpSocket>

#include <googletest.h>

#include <dns/dnsclientprocess.h>
#include <dns/dnslistener.h>
#include <util/net/netutil.h>
#include <util/net/udptable.h>

class DnsClientProcessTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    // Of the next query received
    quint32 receivedProcessId();

protected:
    quint32 m_pid = quint32(QCoreApplication::applicationPid());

    QList<DnsClient> m_clients;

    DnsListener m_listener;
};

void DnsClientProcessTest::SetUp()
{
    NetUtil::windowsSockInit();

    QObject::connect(&m_listener, &DnsListener::queryReceived,
            [&](const DnsClient &client, const QByteArray & /*data*/) {
                m_clients.append(client);
            });

    m_listener.setPort(15353);
    ASSERT_TRUE(m_listener.listen());
}

void DnsClientProcessTest::TearDown()
{
    m_listener.close();

    NetUtil::windowsSockCleanup();
}

quint32 DnsClientProcessTest::receivedProcessId()
{
    m_clients.clear();

    QSignalSpy spy(&m_listener, &DnsListener::queryReceived);
    if (!spy.wait(5000))
        return 0;

    return DnsClientProcess::processId(m_clients.first());
}

TEST_F(DnsClientProcessTest, udp)
{
    // Not bound: of all addresses
    QUdpSocket socket;
    ASSERT_EQ(socket.writeDatagram("query", QHostAddress::LocalHost, m_listener.port()), 5);

    ASSERT_EQ(receivedProcessId(), m_pid);
    ASSERT_FALSE(m_clients.first().tcp);

    // The socket is closed
    socket.close();
    ASSERT_EQ(DnsClientProcess::processId(m_clients.first()), 0);
}

TEST_F(DnsClientProcessTest, tcp)
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, m_listener.port());
    ASSERT_TRUE(socket.waitForConnected(5000));

    socket.write(QByteArray("\0\1q", 3));

    ASSERT_EQ(receivedProcessId(), m_pid);
    ASSERT_TRUE(m_clients.first().tcp);

    // The listener's side is closed
    m_listener.close();
    ASSERT_EQ(DnsClientProcess::processId(m_clients.first()), 0);
}

// The DNS Client listens on the LLMNR port, unless turned off by the policy
TEST_F(DnsClientProcessTest, dnsClient)
{
    const DnsClient client = { .port = 5355, .address = QHostAddress(QHostAddress::LocalHost) };

    bool isIPv6 = false;
    const ip_addr_t ip = NetUtil::hostAddressToIp(client.address, isIPv6);

    if (UdpTable::processId(ip, isIPv6, client.port) == 0) {
        GTEST_SKIP() << "No LLMNR";
    }

    ASSERT_EQ(DnsClientProcess::processId(client), 0);
}
