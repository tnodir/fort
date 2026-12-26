#pragma once

#include <common/fortconf_bind.h>

#include "tst_connfilter.h"

class ConnFilterBindTest : public ConnFilterTest
{
protected:
    DriverCommon::ConnFilterResult connBindFilter(
            const QString &appPath, FORT_CONF_META_CONN &conn, quint8 bindId, quint8 proxyId = 0);
};

DriverCommon::ConnFilterResult ConnFilterBindTest::connBindFilter(
        const QString &appPath, FORT_CONF_META_CONN &conn, quint8 bindId, quint8 proxyId)
{
    FORT_CONF_APP_FIND_RESULT app = confAppFind(appPath);
    app.data.bind_id = bindId;
    app.data.proxy_id = proxyId;

    return DriverCommon::confConnFilter(connFilterConf(), &conn, app);
}

TEST_F(ConnFilterBindTest, connections)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    m_apps << askApp;
    writeConf();

    drvConf()->binds.ip4[0] = NetFormatUtil::textToIp4("10.8.0.2");

    const QString allowedPath = "C:\\App\\allowed.exe";

    // By another interface
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // ... isn't asked
    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("192.168.1.5");
    ASSERT_EQ(connBindFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // By its interface
    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("10.8.0.2");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("10.8.0.2");
    ASSERT_EQ(connBindFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterAsk);

    // The interface isn't connected
    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // Not bound
    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 0), DriverCommon::ConnFilterAllowed);

    // The proxy goes first
    confFlags()->proxy_enabled = true;

    conn = connFilterConn("8.8.8.8");
    conn.local_ip.v4 = NetFormatUtil::textToIp4("192.168.1.5");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1, /*proxyId=*/1), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterBindTest, inbound)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    m_apps << askApp;
    writeConf();

    drvConf()->binds.ip4[0] = NetFormatUtil::textToIp4("10.8.0.2");

    const QString allowedPath = "C:\\App\\allowed.exe";

    const auto inboundConn = [](const char *remoteIp, const char *localIp) {
        FORT_CONF_META_CONN conn = connFilterConn(remoteIp, /*inbound=*/true);
        conn.local_ip.v4 = NetFormatUtil::textToIp4(localIp);
        return conn;
    };

    // To its interface
    FORT_CONF_META_CONN conn = inboundConn("8.8.8.8", "10.8.0.2");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // To another interface
    conn = inboundConn("8.8.8.8", "192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // ... isn't asked
    conn = inboundConn("8.8.8.8", "192.168.1.5");
    ASSERT_EQ(connBindFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // The interface isn't connected
    conn = inboundConn("8.8.8.8", "192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // Not bound
    conn = inboundConn("8.8.8.8", "192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 0), DriverCommon::ConnFilterAllowed);

    // From LAN: to an address, by a broadcast and a multicast
    for (const char *localIp :
            { "192.168.1.5", "255.255.255.255", "192.168.1.255", "224.0.0.251" }) {
        conn = inboundConn("192.168.1.7", localIp);
        conn.ip_proto = IpProto_UDP;
        ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterAllowed) << localIp;
        ASSERT_TRUE(conn.is_local_net);
    }

    // Loopback
    conn = inboundConn("127.0.0.1", "127.0.0.1");
    conn.is_loopback = true;
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1), DriverCommon::ConnFilterAllowed);

    // The proxy goes first
    confFlags()->proxy_enabled = true;

    conn = inboundConn("8.8.8.8", "192.168.1.5");
    ASSERT_EQ(connBindFilter(allowedPath, conn, 1, /*proxyId=*/1), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterBindTest, simulator)
{
    writeConf();

    drvConf()->binds.ip4[0] = NetFormatUtil::textToIp4("10.8.0.2");

    const auto simulate = [&](quint8 ipProto, quint8 bindId) {
        FilterSimConn simConn;
        simConn.appPath = "C:\\App\\allowed.exe";
        simConn.conn = connFilterConn("8.8.8.8");
        simConn.conn.ip_proto = ipProto;

        FORT_CONF_APP_FIND_RESULT app = confAppFind(simConn.appPath);
        app.data.bind_id = bindId;

        FilterSimulator::simulateConn(connFilterConf(), simConn, app, HostMatch());
        return simConn;
    };

    // Bound by the driver
    ASSERT_EQ(simulate(IpProto_TCP, 1).result, DriverCommon::ConnFilterAllowed);

    // Without UDP
    ASSERT_EQ(simulate(IpProto_UDP, 1).conn.reason, FORT_CONN_REASON_BIND_BLOCKED);
    ASSERT_EQ(simulate(IpProto_UDP, 0).result, DriverCommon::ConnFilterAllowed);

    drvConf()->binds.udp_mask = 0x1;
    ASSERT_EQ(simulate(IpProto_UDP, 1).result, DriverCommon::ConnFilterAllowed);

    // The interface isn't connected
    ASSERT_EQ(simulate(IpProto_TCP, 2).conn.reason, FORT_CONN_REASON_BIND_BLOCKED);

    // Inbound: the local address isn't bound
    const auto simulateInbound = [&](const char *localIp) {
        FilterSimConn simConn;
        simConn.appPath = "C:\\App\\allowed.exe";
        simConn.conn = connFilterConn("8.8.8.8", /*inbound=*/true);
        simConn.conn.local_ip.v4 = NetFormatUtil::textToIp4(localIp);

        FORT_CONF_APP_FIND_RESULT app = confAppFind(simConn.appPath);
        app.data.bind_id = 1;

        FilterSimulator::simulateConn(connFilterConf(), simConn, app, HostMatch());
        return simConn;
    };

    ASSERT_EQ(simulateInbound("10.8.0.2").result, DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(simulateInbound("192.168.1.5").conn.reason, FORT_CONN_REASON_BIND_BLOCKED);
}
