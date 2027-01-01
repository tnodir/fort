#pragma once

#include <QCoreApplication>
#include <QFileInfo>
#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

#include <googletest.h>

#include <common/fortconf.h>
#include <dns/hostzonesdb.h>
#include <task/taskzonedownloader.h>
#include <util/conf/confbuffer.h>
#include <util/fileutil.h>
#include <util/net/actionrange.h>
#include <util/net/arearange.h>
#include <util/net/dirrange.h>
#include <util/net/hostmatcher.h>
#include <util/net/hostpattern.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/ipverrange.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/net/portrange.h>
#include <util/net/protorange.h>
#include <util/net/tcptable.h>
#include <util/net/udptable.h>

class NetUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    static TcpConn tcpConn(const QHostAddress &address, quint16 localPort, quint16 remotePort);
    static bool hasTcpConn(const QHostAddress &address, quint16 localPort, quint16 remotePort);
    static void testTcpTableConns(const QHostAddress &listenAddress, const QHostAddress &address);

    static bool runZone(TaskZoneDownloader &zone);
};

void NetUtilTest::SetUp()
{
    Q_INIT_RESOURCE(dns_migrations);

    NetUtil::windowsSockInit();
}

void NetUtilTest::TearDown()
{
    NetUtil::windowsSockCleanup();
}

TcpConn NetUtilTest::tcpConn(const QHostAddress &address, quint16 localPort, quint16 remotePort)
{
    ip_addr_t ip;
    bool isIPv6 = false;
    NetFormatUtil::textToIp(address.toString(), ip, isIPv6);

    TcpConn conn(isIPv6);
    conn.setLocal(ip, localPort);
    conn.setRemote(ip, remotePort);

    return conn;
}

bool NetUtilTest::hasTcpConn(const QHostAddress &address, quint16 localPort, quint16 remotePort)
{
    QSet<TcpConn> conns;
    return TcpTable::readConns(conns) && conns.contains(tcpConn(address, localPort, remotePort));
}

void NetUtilTest::testTcpTableConns(const QHostAddress &listenAddress, const QHostAddress &address)
{
    QTcpServer server;
    ASSERT_TRUE(server.listen(listenAddress));
    const quint16 port = server.serverPort();

    QTcpSocket client;
    client.connectToHost(address, port);
    ASSERT_TRUE(client.waitForConnected(5000));
    ASSERT_TRUE(server.waitForNewConnection(5000));

    const quint16 clientPort = client.localPort();
    ASSERT_TRUE(hasTcpConn(address, clientPort, port));
    ASSERT_TRUE(hasTcpConn(address, port, clientPort));
    ASSERT_FALSE(hasTcpConn(address, clientPort, port + 1));

    const quint32 pid = quint32(QCoreApplication::applicationPid());
    ASSERT_EQ(TcpTable::processId(tcpConn(address, clientPort, port)), pid);
    ASSERT_EQ(TcpTable::processId(tcpConn(address, clientPort, port + 1)), 0);

    // The first closed side waits in TIME_WAIT
    QTcpSocket *peer = server.nextPendingConnection();
    client.disconnectFromHost();
    ASSERT_TRUE(peer->waitForDisconnected(5000));
    peer->close();
    ASSERT_FALSE(hasTcpConn(address, port, clientPort));
    ASSERT_FALSE(hasTcpConn(address, clientPort, port));
    ASSERT_EQ(TcpTable::processId(tcpConn(address, clientPort, port)), 0);
}

TEST_F(NetUtilTest, loopbackBroadcastNetworks)
{
    const QStringList localNetworks = NetUtil::localIpNetworks();

    for (const QString &network : NetUtil::loopbackBroadcastNetworks()) {
        ASSERT_TRUE(localNetworks.contains(network)) << network.toStdString();
    }
}

TEST_F(NetUtilTest, ip4Text)
{
    const QString ip4Str("172.16.0.1");

    ASSERT_EQ(NetFormatUtil::ip4ToText(NetFormatUtil::textToIp4(ip4Str)), ip4Str);
}

TEST_F(NetUtilTest, ip6Text)
{
    const QString ip6Str("::1");

    ASSERT_EQ(NetFormatUtil::ip6ToText(NetFormatUtil::textToIp6(ip6Str)), ip6Str);
}

TEST_F(NetUtilTest, ipAddressText)
{
    ip_addr_t ip;

    ip.v4 = NetFormatUtil::textToIp4("172.16.0.1");
    ASSERT_EQ(NetFormatUtil::ipToAddressText(ip), "172.16.0.1");

    ip.v6 = NetFormatUtil::textToIp6("::1");
    ASSERT_EQ(NetFormatUtil::ipToAddressText(ip, /*isIPv6=*/true), "[::1]");
}

TEST_F(NetUtilTest, hostAddressText)
{
    ASSERT_EQ(NetFormatUtil::hostToAddressText("example.com"), "example.com");
    ASSERT_EQ(NetFormatUtil::hostToAddressText("172.16.0.1"), "172.16.0.1");
    ASSERT_EQ(NetFormatUtil::hostToAddressText("2001:db8::5"), "[2001:db8::5]");
    ASSERT_EQ(NetFormatUtil::hostToAddressText(QString()), QString());
}

TEST_F(NetUtilTest, tcpTableConns)
{
    for (const auto host : { QHostAddress::LocalHost, QHostAddress::LocalHostIPv6 }) {
        testTcpTableConns(host, QHostAddress(host));
    }
}

TEST_F(NetUtilTest, tcpTableProcessListening)
{
    const quint32 pid = quint32(QCoreApplication::applicationPid());

    for (const auto host : { QHostAddress::LocalHost, QHostAddress::LocalHostIPv6 }) {
        const QHostAddress address(host);

        QTcpServer server;
        ASSERT_TRUE(server.listen(address));

        const quint16 port = server.serverPort();

        bool isIPv6 = false;
        const ip_addr_t ip = NetUtil::hostAddressToIp(address, isIPv6);

        ASSERT_TRUE(TcpTable::isProcessListening(pid, ip, isIPv6, port));
        ASSERT_FALSE(TcpTable::isProcessListening(pid + 1, ip, isIPv6, port));

        // Another address
        ip_addr_t otherIp = ip;
        otherIp.data[isIPv6 ? 15 : 0] ^= 2;
        ASSERT_FALSE(TcpTable::isProcessListening(pid, otherIp, isIPv6, port));

        server.close();
        ASSERT_FALSE(TcpTable::isProcessListening(pid, ip, isIPv6, port));
    }
}

TEST_F(NetUtilTest, udpTableProcessId)
{
    const quint32 pid = quint32(QCoreApplication::applicationPid());

    for (const auto host : { QHostAddress::LocalHost, QHostAddress::LocalHostIPv6 }) {
        const QHostAddress address(host);

        bool isIPv6 = false;
        const ip_addr_t ip = NetUtil::hostAddressToIp(address, isIPv6);

        ip_addr_t otherIp = ip;
        otherIp.data[isIPv6 ? 15 : 0] ^= 2;

        QUdpSocket socket;
        ASSERT_TRUE(socket.bind(address));

        const quint16 port = socket.localPort();
        ASSERT_EQ(UdpTable::processId(ip, isIPv6, port), pid);
        ASSERT_EQ(UdpTable::processId(otherIp, isIPv6, port), 0);

        // Bound to all addresses by the sending
        QUdpSocket client;
        ASSERT_EQ(client.writeDatagram("1", address, port), 1);

        const quint16 clientPort = client.localPort();
        ASSERT_NE(clientPort, 0);
        ASSERT_EQ(UdpTable::processId(ip, isIPv6, clientPort), pid);
        ASSERT_EQ(UdpTable::processId(otherIp, isIPv6, clientPort), pid);

        client.close();
        ASSERT_EQ(UdpTable::processId(ip, isIPv6, clientPort), 0);

        socket.close();
        ASSERT_EQ(UdpTable::processId(ip, isIPv6, port), 0);
    }
}

// Listens on all the addresses: the Windows Firewall asks to allow each new path of the program.
// Run it on a test machine by --gtest_also_run_disabled_tests, with a rule allowing the program.
TEST_F(NetUtilTest, DISABLED_tcpTableConnsAny)
{
    for (const auto host : { QHostAddress::LocalHost, QHostAddress::LocalHostIPv6 }) {
        // Of both families: its IPv4 connections are in the IPv4 table
        testTcpTableConns(QHostAddress::Any, QHostAddress(host));
    }
}

TEST_F(NetUtilTest, ipPortAddressText)
{
    ip_addr_t ip;

    ip.v4 = NetFormatUtil::textToIp4("172.16.0.1");
    ASSERT_EQ(NetFormatUtil::ipPortToAddressText(ip, 53), "172.16.0.1:53");

    ip.v6 = NetFormatUtil::textToIp6("2001:db8::1");
    ASSERT_EQ(NetFormatUtil::ipPortToAddressText(ip, 443, /*isIPv6=*/true), "[2001:db8::1]:443");
}

TEST_F(NetUtilTest, textToIp)
{
    ip_addr_t ip;
    bool isIPv6 = true;

    ASSERT_TRUE(NetFormatUtil::textToIp(" 127.0.0.2 ", ip, isIPv6));
    ASSERT_FALSE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip), "127.0.0.2");
    ASSERT_TRUE(NetUtil::isLoopbackIp(ip, isIPv6));

    ASSERT_TRUE(NetFormatUtil::textToIp("[::1]", ip, isIPv6));
    ASSERT_TRUE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip, isIPv6), "::1");
    ASSERT_TRUE(NetUtil::isLoopbackIp(ip, isIPv6));

    ASSERT_TRUE(NetFormatUtil::textToIp("2001:db8::1", ip, isIPv6));
    ASSERT_FALSE(NetUtil::isLoopbackIp(ip, isIPv6));

    ASSERT_FALSE(NetFormatUtil::textToIp("1.1.1", ip, isIPv6));
}

TEST_F(NetUtilTest, hostAddressToIp)
{
    bool isIPv6 = true;

    ip_addr_t ip = NetUtil::hostAddressToIp(QHostAddress("192.0.2.1"), isIPv6);
    ASSERT_FALSE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip), "192.0.2.1");

    ip = NetUtil::hostAddressToIp(QHostAddress("2001:db8::1"), isIPv6);
    ASSERT_TRUE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip, isIPv6), "2001:db8::1");

    // The scope id is dropped
    ip = NetUtil::hostAddressToIp(QHostAddress("fe80::1%5"), isIPv6);
    ASSERT_TRUE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip, isIPv6), "fe80::1");

    // The IPv4-mapped address is IPv4
    ip = NetUtil::hostAddressToIp(QHostAddress("::ffff:192.0.2.2"), isIPv6);
    ASSERT_FALSE(isIPv6);
    ASSERT_EQ(NetFormatUtil::ipToText(ip), "192.0.2.2");
}

TEST_F(NetUtilTest, ip6Bytes01)
{
    const ip6_addr_t ip = NetFormatUtil::textToIp6("ff02::1:3");

    ASSERT_EQ(ip.addr32[0], 0x2ff);
    ASSERT_EQ(ip.addr32[1], 0);
    ASSERT_EQ(ip.addr32[2], 0);
    ASSERT_EQ(ip.addr32[3], 0x3000100);
}

TEST_F(NetUtilTest, ip6Bytes02)
{
    const ip6_addr_t ip = NetFormatUtil::textToIp6("fe80::e58c:84f8:a156:2a23");

    ASSERT_EQ(ip.addr32[0], 0x80fe);
    ASSERT_EQ(ip.addr32[1], 0);
    ASSERT_EQ(ip.addr32[2], 0xf8848ce5);
    ASSERT_EQ(ip.addr32[3], 0x232a56a1);
}

TEST_F(NetUtilTest, ip6Mask01)
{
    const ip6_addr_t ip = NetUtil::applyIp6Mask(NetFormatUtil::textToIp6("::2"), 126);

    ASSERT_EQ(ip.addr32[0], 0);
    ASSERT_EQ(ip.addr32[1], 0);
    ASSERT_EQ(ip.addr32[2], 0);
    ASSERT_EQ(ip.addr32[3], 0x03000000);
}

TEST_F(NetUtilTest, ip4Ranges)
{
    IpRange ipRange;

    ASSERT_FALSE(ipRange.fromText("172.16.0.0/33"));
    ASSERT_FALSE(ipRange.fromText("172.16.0.255/-16"));
    ASSERT_FALSE(ipRange.fromText("10.0.0.32 - 10.0.0.24"));
    ASSERT_EQ(ipRange.errorLineNo(), 1);

    ASSERT_TRUE(ipRange.fromText("172.16.0.1/32"));
    ASSERT_EQ(ipRange.toText(), QString("172.16.0.1\n"));

    ASSERT_TRUE(ipRange.fromText("172.16.0.1/0"));
    ASSERT_EQ(ipRange.toText(), QString("172.16.0.1-255.255.255.255\n"));

    // Simple range
    {
        ASSERT_TRUE(ipRange.fromText("127.0.0.1\n"
                                     "172.16.0.0/20\n"
                                     "192.168.0.0 - 192.168.255.255\n"));
        ASSERT_EQ(ipRange.errorLineNo(), 0);
        ASSERT_EQ(ipRange.pair4Size(), 2);
        ASSERT_EQ(ipRange.ip4Size(), 1);

        const Ip4Pair &ipPair1 = ipRange.pair4At(0);
        ASSERT_EQ(ipPair1.from, NetFormatUtil::textToIp4("172.16.0.0"));
        ASSERT_EQ(ipPair1.to, NetFormatUtil::textToIp4("172.16.15.255"));

        const Ip4Pair &ipPair2 = ipRange.pair4At(1);
        ASSERT_EQ(ipPair2.from, NetFormatUtil::textToIp4("192.168.0.0"));
        ASSERT_EQ(ipPair2.to, NetFormatUtil::textToIp4("192.168.255.255"));

        ASSERT_EQ(ipRange.ip4At(0), NetFormatUtil::textToIp4("127.0.0.1"));
    }

    // Merge ranges
    {
        ASSERT_TRUE(ipRange.fromText("10.0.0.0 - 10.0.0.255\n"
                                     "10.0.0.64 - 10.0.0.128\n"
                                     "10.0.0.128 - 10.0.2.0\n"));
        ASSERT_EQ(ipRange.ip4Size(), 0);
        ASSERT_EQ(ipRange.pair4Size(), 1);

        const Ip4Pair &ipPair1 = ipRange.pair4At(0);
        ASSERT_EQ(ipPair1.from, NetFormatUtil::textToIp4("10.0.0.0"));
        ASSERT_EQ(ipPair1.to, NetFormatUtil::textToIp4("10.0.2.0"));
    }

    // Merge ranges up to the max address
    {
        ASSERT_TRUE(ipRange.fromText("0.0.0.0/0\n"
                                     "10.0.0.0/8\n"));
        ASSERT_EQ(ipRange.toText(), QString("0.0.0.0-255.255.255.255\n"));
    }

    // Keep the widest range with the same start
    {
        ASSERT_TRUE(ipRange.fromText("10.0.0.0/8\n"
                                     "10.0.0.0/24\n"
                                     "10.0.0.0\n"));
        ASSERT_EQ(ipRange.toText(), QString("10.0.0.0-10.255.255.255\n"));
    }
}

TEST_F(NetUtilTest, ip6Ranges)
{
    IpRange ipRange;

    ASSERT_FALSE(ipRange.fromText("::1/129"));
    ASSERT_FALSE(ipRange.fromText("::1/-16"));
    ASSERT_FALSE(ipRange.fromText("::20 - ::18"));
    ASSERT_EQ(ipRange.errorLineNo(), 1);

    ASSERT_TRUE(ipRange.fromText("::1/128"));
    ASSERT_EQ(ipRange.toText(), QString("::1\n"));

    ASSERT_TRUE(ipRange.fromText("2002::/16"));
    ASSERT_EQ(ipRange.toText(), QString("2002::-2002:ffff:ffff:ffff:ffff:ffff:ffff:ffff\n"));

    ASSERT_TRUE(ipRange.fromText("[::2]/126\n"
                                 "[::1]/126\n"));
    ASSERT_EQ(ipRange.toText(), QString("::1-::3\n"));

    // Merge ranges
    ASSERT_TRUE(ipRange.fromText("2002::/16\n"
                                 "2002:1::/32\n"
                                 "2002:ffff:ffff:ffff:ffff:ffff:ffff:ffff - 2003::1\n"
                                 "::1 - ::5\n"
                                 "::5 - ::7\n"
                                 "::9 - ::a\n"));
    ASSERT_EQ(ipRange.toText(),
            QString("::1-::7\n"
                    "::9-::a\n"
                    "2002::-2003::1\n"));
}

TEST_F(NetUtilTest, portRanges)
{
    PortRange portRange;

    ASSERT_FALSE(portRange.fromText("-16"));
    ASSERT_EQ(portRange.errorLineNo(), 1);

    ASSERT_TRUE(portRange.fromText("1-128"));
    ASSERT_EQ(portRange.toText(), QString("1-128\n"));

    // Keep the widest range with the same start
    ASSERT_TRUE(portRange.fromText("1-128\n"
                                   "1-16\n"));
    ASSERT_EQ(portRange.toText(), QString("1-128\n"));

    // TCP Prots
    portRange.setProtoTcp(true);

    ASSERT_TRUE(portRange.fromText("smtp\n"
                                   "http\n"
                                   "https\n"));
    ASSERT_EQ(portRange.toText(),
            QString("25\n"
                    "80\n"
                    "443\n"));

    ASSERT_TRUE(portRange.fromText("ISO_TSAP-SSL"));
    ASSERT_EQ(portRange.toText(), QString("102-465\n"));
}

TEST_F(NetUtilTest, protocolRanges)
{
    ProtoRange protoRange;

    ASSERT_FALSE(protoRange.fromText("-16"));
    ASSERT_EQ(protoRange.errorLineNo(), 1);

    ASSERT_TRUE(protoRange.fromText("1-128"));
    ASSERT_EQ(protoRange.toText(), QString("1-128\n"));

    ASSERT_TRUE(protoRange.fromText("tcp\n"
                                    "udp\n"));
    ASSERT_EQ(protoRange.toText(),
            QString("TCP\n"
                    "UDP\n"));

    ASSERT_TRUE(protoRange.fromText("HOPOPT-IPV6_FRAG"));
    ASSERT_EQ(protoRange.toText(), QString("0-44\n"));

    ASSERT_TRUE(protoRange.fromText("TP++-A/N"));
    ASSERT_EQ(protoRange.toText(), QString("39-107\n"));

    ASSERT_TRUE(protoRange.fromText("AX.25-RAWSOCKET"));
    ASSERT_EQ(protoRange.toText(), QString("93-255\n"));
}

TEST_F(NetUtilTest, protocolNames)
{
    ProtoRange protoRange;

    ASSERT_TRUE(protoRange.fromText("ICMP\n"
                                    "IGMP\n"
                                    "TCP\n"
                                    "UDP\n"
                                    "ICMPv6\n"
                                    "RAWSOCKET\n"));

    bool ok = false;

    ASSERT_EQ(NetUtil::protocolNumber(u"udp", ok), 17);
    ASSERT_TRUE(ok);

    ASSERT_EQ(NetUtil::protocolNumber(u"255", ok), 255);
    ASSERT_TRUE(ok);

    NetUtil::protocolNumber(u"256", ok);
    ASSERT_FALSE(ok);

    ASSERT_FALSE(protoRange.fromText("300"));
}

TEST_F(NetUtilTest, ipVerRanges)
{
    IpVerRange ipVerRange;

    ASSERT_FALSE(ipVerRange.fromText("1"));
    ASSERT_EQ(ipVerRange.errorLineNo(), 1);

    ASSERT_TRUE(ipVerRange.fromText("4"));
    ASSERT_EQ(ipVerRange.toText(), QString("4\n"));

    ASSERT_TRUE(ipVerRange.fromText("6\n"
                                    "4\n"));
    ASSERT_EQ(ipVerRange.toText(),
            QString("4\n"
                    "6\n"));
}

TEST_F(NetUtilTest, directionRanges)
{
    DirRange dirRange;

    ASSERT_FALSE(dirRange.fromText("1"));
    ASSERT_EQ(dirRange.errorLineNo(), 1);

    ASSERT_TRUE(dirRange.fromText("in"));
    ASSERT_EQ(dirRange.toText(), QString("IN\n"));

    ASSERT_TRUE(dirRange.fromText("out\n"
                                  "in\n"));
    ASSERT_EQ(dirRange.toText(),
            QString("IN\n"
                    "OUT\n"));
}

TEST_F(NetUtilTest, areaRanges)
{
    AreaRange areaRange;

    ASSERT_FALSE(areaRange.fromText("1"));
    ASSERT_EQ(areaRange.errorLineNo(), 1);

    ASSERT_TRUE(areaRange.fromText("lan"));
    ASSERT_EQ(areaRange.toText(), QString("LAN\n"));

    ASSERT_TRUE(areaRange.fromText("inet\n"
                                   "localhost\n"
                                   "lan\n"));
    ASSERT_EQ(areaRange.toText(),
            QString("LOCALHOST\n"
                    "LAN\n"
                    "INET\n"));
}

TEST_F(NetUtilTest, areaNames)
{
    for (const quint8 areaId : { FORT_RULE_FILTER_AREA_LOCALHOST, FORT_RULE_FILTER_AREA_LAN,
                 FORT_RULE_FILTER_AREA_INET }) {
        const QString name = AreaRange::areaName(areaId);
        ASSERT_FALSE(name.isEmpty()) << int(areaId);
        ASSERT_EQ(AreaRange::areaIdByName(name), areaId) << qPrintable(name);
        ASSERT_EQ(AreaRange::areaIdByName(name.toUpper()), areaId) << qPrintable(name);
    }

    // The short name
    ASSERT_EQ(AreaRange::areaIdByName("INET"), FORT_RULE_FILTER_AREA_INET);
    ASSERT_EQ(AreaRange::areaIdByName("inet"), FORT_RULE_FILTER_AREA_INET);

    AreaRange areaRange;
    ASSERT_TRUE(areaRange.fromText("Internet"));
    ASSERT_TRUE(areaRange.isInet());

    // Not an area
    ASSERT_EQ(AreaRange::areaIdByName("WAN"), 0);
    ASSERT_EQ(AreaRange::areaIdByName(QString()), 0);
    ASSERT_TRUE(AreaRange::areaName(0).isEmpty());
}

TEST_F(NetUtilTest, actionRanges)
{
    ActionRange actionRange;

    ASSERT_FALSE(actionRange.fromText("1"));
    ASSERT_EQ(actionRange.errorLineNo(), 1);

    ASSERT_TRUE(actionRange.fromText("drop"));
    ASSERT_EQ(actionRange.actionTypeId(), FORT_RULE_FILTER_ACTION_DROP);
    ASSERT_EQ(actionRange.toText(), QString("DROP\n"));

    // The actions by their indexes
    int index = 0;
    while (const quint8 actionTypeId = ActionRange::actionTypeIdAt(index)) {
        const QString name = ActionRange::actionTypeName(actionTypeId);
        ASSERT_EQ(ActionRange::actionTypeIdByName(name), actionTypeId) << qPrintable(name);
        ASSERT_EQ(ActionRange::actionTypeIndex(actionTypeId), index) << qPrintable(name);
        ++index;
    }
    ASSERT_EQ(index, 4);
    ASSERT_EQ(ActionRange::actionTypeTexts().size(), index);
    ASSERT_EQ(ActionRange::actionTypeIconPaths().size(), index);

    // Not an action's id
    ASSERT_EQ(ActionRange::actionTypeIdAt(-1), 0);
    ASSERT_EQ(ActionRange::actionTypeIndex(0), -1);
    ASSERT_EQ(ActionRange::actionTypeIndex(1 << 4), -1);
    ASSERT_TRUE(ActionRange::actionTypeName(0).isEmpty());
    ASSERT_TRUE(ActionRange::actionTypeName(1 << 4).isEmpty());
}

TEST_F(NetUtilTest, hostRanges)
{
    HostRange hostRange;

    // Bad names
    for (const auto &text :
            { "*", "*.", ".", "a..b", "-a.com", "a-.com", "a b.com", "a.com..", "..", "..a.com",
                    ".*.com", "*..com", "*.*", "a**.com", "-*.com", "ä*.com", ".ads*.com" }) {
        ASSERT_FALSE(hostRange.fromText(text)) << text;
        ASSERT_EQ(hostRange.errorLineNo(), 1) << text;
    }

    const QString label63(63, 'a');
    ASSERT_TRUE(hostRange.fromText(label63 + ".com"));
    ASSERT_FALSE(hostRange.fromText(label63 + "a.com"));

    const QString name253 = QStringList(4, label63).join('.').left(253);
    ASSERT_TRUE(hostRange.fromText(name253));
    ASSERT_FALSE(hostRange.fromText(name253 + "a"));

    ASSERT_FALSE(hostRange.fromText("example.com\n# comment\nbad..name"));
    ASSERT_EQ(hostRange.errorLineNo(), 3);

    // Normalized names
    ASSERT_TRUE(hostRange.fromText(
            "Example.COM.\n*.Sub.Example.com\n_dmarc.example.org\nlocalhost\nexample.com"));
    ASSERT_EQ(hostRange.size(), 4);
    ASSERT_EQ(hostRange.toText(),
            QString("*.sub.example.com\n_dmarc.example.org\nexample.com\nlocalhost\n"));

    // The name and its subdomains
    ASSERT_TRUE(hostRange.fromText(".Example.com.\n*.example.com\n.org"));
    ASSERT_EQ(hostRange.size(), 4);
    ASSERT_EQ(hostRange.toText(), QString("*.example.com\n*.org\nexample.com\norg\n"));

    // The masks
    ASSERT_TRUE(hostRange.fromText("Ads*.Example.com.\n*.example.com\ngoogle.*\n*.*.com\n"
                                   "*telemetry*\nads*.example.com"));
    ASSERT_EQ(hostRange.size(), 5);
    ASSERT_EQ(hostRange.patternNames().size(), 4);
    ASSERT_EQ(hostRange.toText(),
            QString("*.*.com\n*.example.com\n*telemetry*\nads*.example.com\ngoogle.*\n"));

    QString masksText;
    for (int i = 0; i < HostRange::patternNamesMax; ++i) {
        masksText += QString("a%1*.com\n").arg(i);
    }
    ASSERT_TRUE(hostRange.fromText(masksText));
    ASSERT_FALSE(hostRange.fromText(masksText + "example.com\nb*.com"));
    ASSERT_EQ(hostRange.errorLineNo(), HostRange::patternNamesMax + 2);

    // Internationalized names
    ASSERT_TRUE(hostRange.fromText(QString::fromUtf16(u"München.de\n"
                                                      u".Пример.РФ.")));
    ASSERT_EQ(hostRange.toText(),
            QString("*.xn--e1afmkfd.xn--p1ai\nxn--e1afmkfd.xn--p1ai\nxn--mnchen-3ya.de\n"));

    ASSERT_FALSE(hostRange.fromText(QString::fromUtf16(u"ä..com")));
    ASSERT_FALSE(hostRange.fromText(QString(60, QChar(0x00e4)) + ".com"));

    // The names with their subdomains
    hostRange.setWithSubdomains(true);
    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.org\n.example.net\nads*.example.com"));
    ASSERT_EQ(hostRange.size(), 7);
    ASSERT_EQ(hostRange.toText(),
            QString("*.example.com\n*.example.net\n*.example.org\nads*.example.com\n"
                    "example.com\nexample.net\nexample.org\n"));
}

TEST_F(NetUtilTest, hostPattern)
{
    struct PatternNames
    {
        const char *pattern;
        QVector<const char *> matched;
        QVector<const char *> notMatched;
    };

    const PatternNames list[] = {
        // Inside of a label
        { "ads*.example.com", { "ads.example.com", "ads1.example.com" },
                { "xads1.example.com", "ads1.x.example.com", "a.ads1.example.com",
                        "ads1.example.com.net", "example.com" } },
        { "a.*.com", { "a.b.com" }, { "a.b.c.com", "a.com", "x.a.b.com" } },
        { "a*b*c.com", { "abc.com", "axxbxxc.com", "ababc.com", "abcbc.com" },
                { "axxbxx.com", "abcb.com", "ab.c.com" } },
        // The trailing one
        { "google.*", { "google.com", "google.co.uk" },
                { "google", "www.google.com", "googlex.com" } },
        { "ads*", { "ads", "ads1.example.com" }, { "xads", "a.ads" } },
        // The leading one
        { "*xample.com", { "xample.com", "example.com", "a.b.example.com" },
                { "example.org", "example.com.net", "xample.co" } },
        { "*.ads*.example.com", { "x.ads1.example.com", "y.x.ads.example.com" },
                { "ads1.example.com", "x.ads1.y.example.com" } },
        // Both
        { "*telemetry*", { "telemetry", "telemetry.example.com", "a.xtelemetryx.example.com" },
                { "tele.metry.com", "telemetr.com" } },
        { "*a.b*", { "a.b", "xa.bx.a.by", "c.xa.b.c" }, { "a.xb", "ax.b", "a" } },
    };

    for (const auto &item : list) {
        for (const char *name : item.matched) {
            ASSERT_TRUE(HostPattern::match(item.pattern, name)) << item.pattern << ' ' << name;
        }
        for (const char *name : item.notMatched) {
            ASSERT_FALSE(HostPattern::match(item.pattern, name)) << item.pattern << ' ' << name;
        }
    }
}

TEST_F(NetUtilTest, hostMatcherHostFilters)
{
    HostMatcher hostMatcher;

    HostRange hostRange;

    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.com"));
    hostMatcher.addHostFilter(hostRange);

    ASSERT_TRUE(hostRange.fromText("www.example.com"));
    hostMatcher.addHostFilter(hostRange);

    ASSERT_TRUE(hostRange.fromText("*.example.com\nexample.org\nads*.example.net"));
    hostMatcher.addHostFilter(hostRange);

    ASSERT_TRUE(hostMatcher.match(u"example.net").isEmpty());

    ASSERT_EQ(hostMatcher.match(u"example.com").nameIds,
            QVector<quint64>({ HostRange::nameId(u"example.com") }));
    ASSERT_EQ(hostMatcher.match(u"example.org").nameIds,
            QVector<quint64>({ HostRange::nameId(u"example.org") }));
    ASSERT_EQ(hostMatcher.match(u"Ads1.example.net.").nameIds,
            QVector<quint64>({ HostRange::nameId(u"ads*.example.net") }));

    // The wildcard of two filters isn't repeated
    {
        const HostMatch match = hostMatcher.match(u"www.Example.com.");
        ASSERT_FALSE(match.isEmpty());
        ASSERT_EQ(match.zonesMask, 0);
        ASSERT_EQ(match.nameIds,
                QVector<quint64>({ HostRange::nameId(u"www.example.com"),
                        HostRange::nameId(u"*.example.com") }));
    }
}

TEST_F(NetUtilTest, hostRangeNameIds)
{
    HostRange hostRange;

    // The name with its subdomains is listed as the name and its "*." wildcard
    ASSERT_TRUE(hostRange.fromText(".Example.com\nads*.example.net"));

    QVector<quint64> nameIds = {
        HostRange::nameId(u"example.com"),
        HostRange::wildcardNameId(u"example.com"),
        HostRange::nameId(u"ads*.example.net"),
    };
    std::sort(nameIds.begin(), nameIds.end());

    ASSERT_EQ(hostRange.nameIds(), nameIds);
    ASSERT_EQ(hostRange.sizeToWrite(), int(FORT_CONF_RULE_FILTER_HOST_SIZE(3)));

    ASSERT_EQ(HostRange::wildcardNameId(u"example.com"), HostRange::nameId(u"*.example.com"));
    ASSERT_NE(HostRange::nameId(u"example.com"), HostRange::nameId(u"example.org"));
    ASSERT_NE(HostRange::nameId(u"example.com"), 0u);
}

namespace {

inline constexpr quint32 allZonesMask = quint32(-1);

}

TEST_F(NetUtilTest, hostZonesDb)
{
    HostZonesDb db(":memory:");
    ASSERT_TRUE(db.open());
    ASSERT_EQ(db.zonesMask(), 0);

    HostRange hostRange;

    ASSERT_TRUE(hostRange.fromText("Example.COM.\n*.Sub.Example.com\nlocalhost"));
    ASSERT_TRUE(db.setZone(1, "c1", hostRange));

    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.com"));
    ASSERT_TRUE(db.setZone(3, "c3", hostRange));

    ASSERT_EQ(db.zonesMask(), 0b101);

    // Only the enabled Zones are matched
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0);

    db.setEnabledMask(0b001);
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0b001);

    db.setEnabledMask(0b1111);

    // Only the Zones of the mask are matched
    ASSERT_EQ(db.match(u"example.com", 0b100), 0b100);
    ASSERT_EQ(db.match(u"example.com", 0b010), 0);
    ASSERT_EQ(db.match(u"example.com", 0), 0);

    // Exact names
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0b101);
    ASSERT_EQ(db.match(u"EXAMPLE.com.", allZonesMask), 0b101);
    ASSERT_EQ(db.match(u"localhost", allZonesMask), 0b001);
    ASSERT_EQ(db.match(u"example.co", allZonesMask), 0);
    ASSERT_EQ(db.match(u"xexample.com", allZonesMask), 0);

    // Wildcards: the subdomains of any depth, not the domain itself
    ASSERT_EQ(db.match(u"www.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"sub.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"a.sub.example.com", allZonesMask), 0b101);
    ASSERT_EQ(db.match(u"b.a.Sub.example.com.", allZonesMask), 0b101);
    ASSERT_EQ(db.match(u"asub.example.org", allZonesMask), 0);

    // The parent domains of the Zones of the mask only
    ASSERT_EQ(db.match(u"a.sub.example.com", 0b001), 0b001);
    ASSERT_EQ(db.match(u"a.sub.example.com", 0b100), 0b100);

    // The name and its subdomains
    ASSERT_TRUE(hostRange.fromText(".example.net"));
    ASSERT_TRUE(db.setZone(2, "c2", hostRange));

    ASSERT_EQ(db.match(u"example.net", allZonesMask), 0b010);
    ASSERT_EQ(db.match(u"a.b.example.net", allZonesMask), 0b010);
    ASSERT_EQ(db.match(u"xexample.net", allZonesMask), 0);

    // The masks
    ASSERT_TRUE(hostRange.fromText("ads*.example.net\n*telemetry*"));
    ASSERT_TRUE(db.setZone(4, "c4", hostRange));

    ASSERT_EQ(db.match(u"Ads1.example.net.", allZonesMask), 0b1010);
    ASSERT_EQ(db.match(u"a.telemetry.example.com", allZonesMask), 0b1100);
    ASSERT_EQ(db.match(u"a.ads1.example.net", allZonesMask), 0b0010);

    // The masks of the Zones of the mask only
    ASSERT_TRUE(hostRange.fromText("*telemetry*"));
    ASSERT_TRUE(db.setZone(5, "c5", hostRange));

    db.setEnabledMask(0b11111);

    ASSERT_EQ(db.match(u"a.telemetry.example.com", allZonesMask), 0b11100);
    ASSERT_EQ(db.match(u"a.telemetry.example.com", 0b01001), 0b01000);
    ASSERT_EQ(db.match(u"a.telemetry.example.com", 0b00011), 0);
    ASSERT_EQ(db.match(u"Ads1.example.net.", 0b01000), 0b01000);
    ASSERT_EQ(db.match(u"Ads1.example.net.", 0b00010), 0b00010);
}

// The match by two masks at once is split by them: the DNS forwarder matches an answer's name by
// the Block and referenced Zones together
TEST_F(NetUtilTest, hostZonesDbMasksUnion)
{
    HostZonesDb db(":memory:");
    ASSERT_TRUE(db.open());

    HostRange hostRange;

    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.org\nads*.example.net"));
    ASSERT_TRUE(db.setZone(1, "c1", hostRange));

    ASSERT_TRUE(hostRange.fromText("www.example.org\n*.example.com\n*telemetry*"));
    ASSERT_TRUE(db.setZone(2, "c2", hostRange));

    ASSERT_TRUE(hostRange.fromText("example.org\nads1.example.net\n*.telemetry.example.com"));
    ASSERT_TRUE(db.setZone(3, "c3", hostRange));

    // A disabled Zone
    ASSERT_TRUE(hostRange.fromText("example.com\n*telemetry*"));
    ASSERT_TRUE(db.setZone(4, "c4", hostRange));

    db.setEnabledMask(0b0111);

    const QStringList names = { "example.com", "www.example.com", "example.org", "www.example.org",
        "ads1.example.net", "a.telemetry.example.com", "example.net" };

    for (const QString &name : names) {
        for (quint32 maskA = 0; maskA <= 0b1111; ++maskA) {
            for (quint32 maskB = 0; maskB <= 0b1111; ++maskB) {
                const quint32 unionMask = db.match(name, maskA | maskB);

                ASSERT_EQ(unionMask & maskA, db.match(name, maskA)) << qPrintable(name) << maskA;
                ASSERT_EQ(unionMask & maskB, db.match(name, maskB)) << qPrintable(name) << maskB;
            }
        }
    }
}

TEST_F(NetUtilTest, hostZonesDbUpdateZones)
{
    HostZonesDb db(":memory:");
    ASSERT_TRUE(db.open());
    db.setEnabledMask(0b111);

    HostRange hostRange;

    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.org"));
    ASSERT_TRUE(db.setZone(1, "c1", hostRange));

    ASSERT_TRUE(hostRange.fromText("example.com\n*.example.net\nads*.example.net"));
    ASSERT_TRUE(db.setZone(2, "c2", hostRange));

    ASSERT_TRUE(db.isZoneActual(2, "c2", false));
    ASSERT_FALSE(db.isZoneActual(2, "c2", true));
    ASSERT_FALSE(db.isZoneActual(2, "c1", false));
    ASSERT_FALSE(db.isZoneActual(3, "c2", false));

    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0b11);
    ASSERT_EQ(db.match(u"ads1.example.net", allZonesMask), 0b10);

    // The Zone's names are replaced
    hostRange.setWithSubdomains(true);
    ASSERT_TRUE(hostRange.fromText("example.net\ntrack*.example.net"));
    ASSERT_TRUE(db.setZone(2, "c2a", hostRange));

    ASSERT_TRUE(db.isZoneActual(2, "c2a", true));
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0b01);
    ASSERT_EQ(db.match(u"example.net", allZonesMask), 0b10);
    ASSERT_EQ(db.match(u"www.example.net", allZonesMask), 0b10);
    ASSERT_EQ(db.match(u"ads1.example.net", allZonesMask), 0b10);
    ASSERT_EQ(db.match(u"track1.example.net", allZonesMask), 0b10);

    ASSERT_FALSE(db.removeZone(3));

    // The names of the removed Zone only are removed
    ASSERT_TRUE(db.removeZone(2));
    ASSERT_EQ(db.zonesMask(), 0b01);
    ASSERT_FALSE(db.isZoneActual(2, "c2a", true));
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0b01);
    ASSERT_EQ(db.match(u"www.example.org", allZonesMask), 0b01);
    ASSERT_EQ(db.match(u"www.example.net", allZonesMask), 0);
    ASSERT_EQ(db.match(u"track1.example.net", allZonesMask), 0);

    // The other Zones are removed
    ASSERT_FALSE(db.retainZones(0b101));

    ASSERT_TRUE(db.retainZones(0b100));
    ASSERT_EQ(db.zonesMask(), 0);
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0);
}

TEST_F(NetUtilTest, taskTasix)
{
    const QByteArray buf = FileUtil::readFileData(":/data/tasix-mrlg.html");
    ASSERT_FALSE(buf.isEmpty());

    TaskZoneDownloader tasix;
    tasix.setZoneId(1);
    tasix.setSort(true);
    tasix.setEmptyNetMask(24);
    tasix.setPattern("^\\*\\D{2,5}([\\d./-]{7,})");

    const auto text = QString::fromLatin1(buf);
    const auto list = tasix.parseAddresses(text);
    ASSERT_FALSE(list.isEmpty());

    const QString cachePath("./zones/");

    tasix.setCachePath(cachePath);
    ASSERT_TRUE(tasix.storeAddresses(list));

    const QFileInfo out(cachePath + "tasix-mrlg.txt");
    ASSERT_TRUE(tasix.saveAddressesAsText(out.filePath()));
    ASSERT_GT(out.size(), 0);
}

bool NetUtilTest::runZone(TaskZoneDownloader &zone)
{
    QSignalSpy spy(&zone, &TaskWorker::finished);
    zone.run();
    return (!spy.isEmpty() || spy.wait(5000)) && spy.first().first().toBool();
}

TEST_F(NetUtilTest, taskLocalFile)
{
    const QString filePath = QFileInfo("./zone-local.txt").absoluteFilePath();
    ASSERT_TRUE(FileUtil::writeFile(filePath, "1.1.1.1\n2.2.2.2\n"));

    TaskZoneDownloader zone;
    zone.setZoneId(6);
    zone.setSort(true);
    zone.setPattern(R"(^\s*(\S+))");
    zone.setUrl(filePath);
    zone.setCachePath("./zones/");

    ASSERT_TRUE(runZone(zone));
    ASSERT_TRUE(zone.changed());
    ASSERT_EQ(zone.addressCount(), 2);
    ASSERT_TRUE(zone.sourceModTime().isValid());

    // The unchanged file isn't read: its list would be stored without the checksum
    zone.setTextChecksum({});
    ASSERT_TRUE(runZone(zone));
    ASSERT_FALSE(zone.changed());

    // A list not parsed isn't taken for an unchanged one by the next run
    ASSERT_TRUE(FileUtil::writeFile(filePath, "1.1.1.1\nbad\n"));
    zone.setSourceModTime({});
    ASSERT_FALSE(runZone(zone));
    ASSERT_FALSE(runZone(zone));
    ASSERT_FALSE(zone.changed());

    // The previous addresses are kept with their cache
    ASSERT_TRUE(zone.textChecksum().isEmpty());
    ASSERT_EQ(zone.addressCount(), 2);

    QString text;
    ASSERT_TRUE(zone.loadAddressesText(text));
    ASSERT_EQ(text, QString("1.1.1.1\n2.2.2.2\n"));

    // They aren't kept without it
    ASSERT_TRUE(FileUtil::removeFile(zone.cacheFileBinPath()));
    ASSERT_FALSE(runZone(zone));
    ASSERT_EQ(zone.addressCount(), 0);

    // A missing file isn't taken for an unchanged one either
    ASSERT_TRUE(FileUtil::removeFile(filePath));
    zone.setAddressCount(2);
    ASSERT_FALSE(runZone(zone));
    ASSERT_FALSE(runZone(zone));
}

TEST_F(NetUtilTest, taskTextInline)
{
    TaskZoneDownloader zone;
    zone.setZoneId(7);
    zone.setSort(true);
    zone.setPattern(R"(^\s*([\d./-]+))");
    zone.setTextInline("1.1.1.1\n2.2.2.2\n");
    zone.setCachePath("./zones/");

    ASSERT_TRUE(runZone(zone));
    ASSERT_EQ(zone.addressCount(), 2);

    // A text not of addresses is an error: the previous ones are kept
    zone.setTextInline("# comment\nbad\n");
    ASSERT_FALSE(runZone(zone));
    ASSERT_EQ(zone.addressCount(), 2);

    // The cleared text clears the addresses
    for (const bool isHosts : { false, true }) {
        zone.setIsHosts(isHosts);

        for (const char *text : { "", "# comment\n; 1.1.1.1\n \n" }) {
            zone.setTextInline("1.1.1.1\n");
            ASSERT_TRUE(runZone(zone));
            ASSERT_EQ(zone.addressCount(), 1);

            zone.setTextInline(text);
            ASSERT_TRUE(runZone(zone));
            ASSERT_TRUE(zone.changed());
            ASSERT_EQ(zone.addressCount(), 0);

            QString cachedText;
            ASSERT_TRUE(zone.loadAddressesText(cachedText));
            ASSERT_TRUE(cachedText.trimmed().isEmpty());

            ASSERT_TRUE(zone.loadAddresses());
            ASSERT_FALSE(zone.zoneData().isEmpty());

            // The cache is up to date
            ASSERT_TRUE(runZone(zone));
            ASSERT_FALSE(zone.changed());
        }
    }

    // An empty file is an error
    const QString filePath = QFileInfo("./zone-empty.txt").absoluteFilePath();
    ASSERT_TRUE(FileUtil::writeFile(filePath, "# comment\n"));

    zone.setUrl(filePath);
    ASSERT_FALSE(runZone(zone));
}

TEST_F(NetUtilTest, taskJson)
{
    const QByteArray buf = FileUtil::readFileData(":/data/aws-ip-ranges.json");
    ASSERT_FALSE(buf.isEmpty());

    TaskZoneDownloader aws;
    aws.setZoneId(3);
    aws.setIsJson(true);
    aws.setSort(true);
    aws.setPattern(R"(^\s*(\S+))");
    aws.setUrl("https://ip-ranges.amazonaws.com/ip-ranges.json");

    aws.setCachePath("./zones/");

    // All strings: a string not of an address is skipped
    QStringList strings;
    ASSERT_TRUE(aws.parseJsonStrings(buf, strings));
    ASSERT_GT(strings.size(), 7);

    ASSERT_TRUE(aws.storeJsonData(buf));
    ASSERT_EQ(aws.addressCount(), 7);

    const QString allChecksum = aws.textChecksum();

    aws.setJsonFilter("prefixes[service=EC2].ip_prefix, ipv6_prefixes[service=EC2].ipv6_prefix");

    ASSERT_TRUE(aws.storeJsonData(buf));
    ASSERT_EQ(aws.addressCount(), 3);
    ASSERT_NE(aws.textChecksum(), allChecksum);

    IpRange ipRange;
    ASSERT_TRUE(ConfBuffer(aws.zoneData()).loadZone(ipRange));
    ASSERT_EQ(ipRange.pair4Size(), 2);
    ASSERT_EQ(ipRange.pair6Size(), 1);

    ASSERT_TRUE(aws.changed());

    // The cache is up to date
    ASSERT_TRUE(aws.storeJsonData(buf));
    ASSERT_FALSE(aws.changed());
    ASSERT_EQ(aws.addressCount(), 3);

    // No addresses: the cached ones are kept
    ASSERT_FALSE(aws.storeJsonData(R"({ "a": "b" })"));
    ASSERT_FALSE(aws.changed());
    ASSERT_EQ(aws.addressCount(), 3);

    // The same list is stored again after a failure
    aws.setAddressCount(0);
    ASSERT_TRUE(aws.storeJsonData(buf));
    ASSERT_TRUE(aws.changed());
    ASSERT_EQ(aws.addressCount(), 3);

    // A string isn't split into lines
    aws.setJsonFilter({});
    ASSERT_TRUE(aws.storeJsonData(R"({ "a": "1.1.1.1\n2.2.2.2" })"));
    ASSERT_EQ(aws.addressCount(), 1);

    ASSERT_TRUE(ConfBuffer(aws.zoneData()).loadZone(ipRange));
    ASSERT_EQ(ipRange.ip4Size(), 1);

    // A bad filter or document
    aws.setJsonFilter("prefixes.");
    ASSERT_FALSE(aws.parseJsonStrings(buf, strings));

    aws.setJsonFilter({});
    ASSERT_FALSE(aws.parseJsonStrings("{", strings));
}

TEST_F(NetUtilTest, taskHosts)
{
    TaskZoneDownloader hosts;
    hosts.setZoneId(2);
    hosts.setIsHosts(true);
    hosts.setPattern(R"(^\s*(\S+))");

    const QString text("# comment\nWWW.Example.com # inline comment\n\n*.example.org\n");
    const auto list = hosts.parseAddresses(text);
    ASSERT_EQ(list.size(), 2);

    const QString cachePath("./zones/");

    hosts.setCachePath(cachePath);
    ASSERT_TRUE(hosts.storeHosts(list));

    // The driver gets an empty address list
    const QByteArray zoneData = hosts.zoneData();
    ASSERT_FALSE(zoneData.isEmpty());

    ASSERT_TRUE(hosts.loadAddresses());
    ASSERT_EQ(hosts.zoneData(), zoneData);

    IpRange ipRange;
    ASSERT_TRUE(ConfBuffer(zoneData).loadZone(ipRange));
    ASSERT_TRUE(ipRange.isEmpty());

    // The cache keeps the names
    const QString filePath(cachePath + "hosts.txt");
    ASSERT_TRUE(hosts.saveAddressesAsText(filePath));

    QString savedText;
    ASSERT_TRUE(FileUtil::readFile(filePath, savedText));
    ASSERT_EQ(savedText, QString("*.example.org\nwww.example.com\n"));

    // The cache of another checksum isn't saved and is kept
    const QString binChecksum = hosts.binChecksum();
    const QString badFilePath(cachePath + "hosts-bad.txt");
    FileUtil::removeFile(badFilePath);

    hosts.setBinChecksum("bad");
    ASSERT_FALSE(hosts.saveAddressesAsText(badFilePath));
    ASSERT_FALSE(FileUtil::fileExists(badFilePath));

    hosts.setBinChecksum(binChecksum);
    ASSERT_TRUE(hosts.saveAddressesAsText(filePath));

    // The Zone isn't loaded yet
    TaskZoneDownloader emptyZone;
    emptyZone.setZoneId(31);
    emptyZone.setCachePath(cachePath);
    ASSERT_FALSE(emptyZone.saveAddressesAsText(badFilePath));
    ASSERT_FALSE(FileUtil::fileExists(badFilePath));

    ASSERT_FALSE(hosts.storeHosts({ u"bad..name" }));
}

TEST_F(NetUtilTest, taskBadCache)
{
    for (const bool isHosts : { false, true }) {
        TaskZoneDownloader zone;
        zone.setZoneId(7);
        zone.setIsHosts(isHosts);
        zone.setSort(true);
        zone.setPattern(R"(^\s*(\S+))");
        zone.setCachePath("./zones/");
        zone.setTextInline(isHosts ? "www.example.com\n" : "1.1.1.1\n");

        ASSERT_TRUE(runZone(zone));
        ASSERT_TRUE(runZone(zone));
        ASSERT_FALSE(zone.changed());

        // The unchanged list is stored again, when its cache file is damaged
        ASSERT_TRUE(FileUtil::writeFileData(zone.cacheFileBinPath(), "bad"));

        QString text;
        ASSERT_FALSE(zone.loadAddressesText(text));

        ASSERT_TRUE(runZone(zone));
        ASSERT_TRUE(zone.changed());
        ASSERT_EQ(zone.addressCount(), 1);

        ASSERT_TRUE(zone.loadAddressesText(text));
        ASSERT_EQ(text.trimmed(), zone.textInline().trimmed());
    }
}

TEST_F(NetUtilTest, taskStoreThread)
{
    TaskZoneDownloader hosts;
    hosts.setZoneId(4);
    hosts.setIsHosts(true);
    hosts.setPattern(R"(^\s*(\S+))");
    hosts.setCachePath("./zones/");
    hosts.setTextInline("www.example.com\n");

    QSignalSpy spy(&hosts, &TaskWorker::finished);

    // Stored by a thread of its own
    hosts.run();
    ASSERT_TRUE(spy.isEmpty());

    ASSERT_TRUE(spy.wait());
    ASSERT_EQ(spy.size(), 1);
    ASSERT_TRUE(spy.at(0).at(0).toBool());
    ASSERT_EQ(hosts.addressCount(), 1);

    // The abort waits for the store and reports the cache file's new checksum
    hosts.setTextInline("www.example.org\n");

    hosts.run();
    hosts.finish();

    ASSERT_EQ(spy.size(), 2);
    ASSERT_TRUE(spy.at(1).at(0).toBool());

    HostRange hostRange;
    ASSERT_TRUE(TaskZoneDownloader::loadHosts(
            hosts.cacheFileBinPath(), hosts.binChecksum(), /*subdomains=*/false, hostRange));
    ASSERT_EQ(hostRange.toText(), QString("www.example.org\n"));

    // The thread's end posted before the abort finishes nothing
    QCoreApplication::sendPostedEvents(&hosts);
    ASSERT_EQ(spy.size(), 2);
}

TEST_F(NetUtilTest, taskHostsFile)
{
    TaskZoneDownloader hosts;
    hosts.setZoneId(3);
    hosts.setIsHosts(true);
    hosts.setHostSubdomains(true);
    hosts.setPattern(R"((?:^\s*[^#\s]\S*|\G(?!^))(?:\s+(?:localhost(?:\.localdomain)?|local)"
                     R"(|broadcasthost|ip6-\S+|0\.0\.0\.0)(?=\s|#|$))*+\s+([^#\s]\S*))");

    const QString text("# comment\n127.0.0.1 localhost\n127.0.0.1 localhost.localdomain\n"
                       "127.0.0.1 local\n255.255.255.255 broadcasthost\n::1 ip6-localhost\n"
                       "::1 localhost ip6-localhost ip6-loopback\n"
                       "0.0.0.0 0.0.0.0\n  # indented comment\n0.0.0.0 # no name\n"
                       "0.0.0.0 Ads.Example.com # inline comment\n"
                       "127.0.0.1\tlocal.example.org\r\n0.0.0.0 0.0.0.0.example.net\n"
                       "  no-address.example.com\n"
                       "0.0.0.0 alias1.example.com\talias2.example.com  alias3.example.com\r\n"
                       "127.0.0.1 localhost alias.example.org # commented.example.org\n");
    const auto list = hosts.parseAddresses(text);
    ASSERT_EQ(list.size(), 7);

    hosts.setCachePath("./zones/");
    ASSERT_TRUE(hosts.storeHosts(list));

    HostRange hostRange;
    ASSERT_TRUE(TaskZoneDownloader::loadHosts(
            hosts.cacheFileBinPath(), hosts.binChecksum(), hosts.hostSubdomains(), hostRange));

    HostZonesDb db(":memory:");
    ASSERT_TRUE(db.open());
    ASSERT_TRUE(db.setZone(hosts.zoneId(), hosts.binChecksum(), hostRange));
    db.setEnabledMask(0b100);

    // The names with their subdomains
    ASSERT_EQ(db.match(u"ads.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"www.ads.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"local.example.org", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"0.0.0.0.example.net", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"example.com", allZonesMask), 0);
    ASSERT_EQ(db.match(u"no-address.example.com", allZonesMask), 0);

    // All the names after an address
    ASSERT_EQ(db.match(u"alias1.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"alias2.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"alias3.example.com", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"alias.example.org", allZonesMask), 0b100);
    ASSERT_EQ(db.match(u"commented.example.org", allZonesMask), 0);

    // Not the hosts file's own names
    ASSERT_EQ(db.match(u"localhost", allZonesMask), 0);
    ASSERT_EQ(db.match(u"ip6-loopback", allZonesMask), 0);
    ASSERT_EQ(db.match(u"printer.local", allZonesMask), 0);
    ASSERT_EQ(db.match(u"0.0.0.0", allZonesMask), 0);
}
