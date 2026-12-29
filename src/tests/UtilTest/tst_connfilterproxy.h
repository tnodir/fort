#pragma once

#include <common/fortconf_proxy.h>

#include <model/connlistmodel.h>
#include <util/fileutil.h>

#include "tst_connfilter.h"

class ConnFilterProxyTest : public ConnFilterTest
{
protected:
    bool connProxySkipped(FORT_CONF_META_CONN &conn, quint8 proxyId);
    quint16 connRelayPort(FORT_CONF_META_CONN &conn, quint8 proxyId);
    quint8 connNetProxyId(FORT_CONF_META_CONN &conn, quint8 proxyId);
    FORT_CONF_APP_FIND_RESULT proxyAppFind(const QString &appPath, quint8 proxyId);
    DriverCommon::ConnFilterResult connProxyFilter(
            const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId);
    bool connAskAllowed(
            const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId, quint8 reason);
    void checkRelayReauthKept(
            const QString &appPath, const FORT_CONF_META_CONN &relayConn, quint8 proxyId);
    FilterSimConn connSimulated(
            const QString &appPath, const FORT_CONF_META_CONN &conn, quint8 proxyId);
    void checkSimRedirected(const FORT_CONF_META_CONN &conn, quint8 proxyId = 1);
    void checkSimNotRedirected(const FORT_CONF_META_CONN &conn, quint8 proxyId = 1);
};

bool ConnFilterProxyTest::connProxySkipped(FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    return connRelayPort(conn, proxyId) == 0;
}

quint16 ConnFilterProxyTest::connRelayPort(FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FORT_CONF_CONN_FILTER filter = confConnFilter();
    const FORT_APP_DATA appData = { .proxy_id = proxyId };

    return fort_conf_conn_proxy_relayed(&filter, &conn)
            ? fort_conf_conn_proxy_relay_port(&filter, &conn, appData)
            : 0;
}

quint8 ConnFilterProxyTest::connNetProxyId(FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FORT_CONF_CONN_FILTER filter = confConnFilter();
    const FORT_APP_DATA appData = { .proxy_id = proxyId };

    return fort_conf_conn_net_proxy_id(&filter, &conn, appData);
}

FORT_CONF_APP_FIND_RESULT ConnFilterProxyTest::proxyAppFind(const QString &appPath, quint8 proxyId)
{
    FORT_CONF_APP_FIND_RESULT app = confAppFind(appPath);
    app.data.proxy_id = proxyId;

    return app;
}

DriverCommon::ConnFilterResult ConnFilterProxyTest::connProxyFilter(
        const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FORT_CONF_APP_FIND_RESULT app = proxyAppFind(appPath, proxyId);

    return DriverCommon::confConnFilter(connFilterConf(), &conn, app);
}

bool ConnFilterProxyTest::connAskAllowed(
        const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId, quint8 reason)
{
    const FORT_CONF_APP_FIND_RESULT app = proxyAppFind(appPath, proxyId);

    const FORT_CONF_CONN_FILTER filter = confConnFilter();

    return fort_conf_conn_ask_allowed(&filter, &conn, app.data, reason);
}

void ConnFilterProxyTest::checkRelayReauthKept(
        const QString &appPath, const FORT_CONF_META_CONN &relayConn, quint8 proxyId)
{
    // Blocked on the first pass
    FORT_CONF_META_CONN conn = relayConn;
    ASSERT_EQ(connProxyFilter(appPath, conn, proxyId), DriverCommon::ConnFilterBlocked);

    // ... permitted hard on the reauthorization
    conn = relayConn;
    conn.relay_reauth = true;
    ASSERT_EQ(connProxyFilter(appPath, conn, proxyId), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);
}

FilterSimConn ConnFilterProxyTest::connSimulated(
        const QString &appPath, const FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FORT_CONF_APP_FIND_RESULT app = proxyAppFind(appPath, proxyId);

    FilterSimConn simConn;
    simConn.appPath = appPath;
    simConn.conn = conn;

    FilterSimulator::simulateConn(connFilterConf(), simConn, app, HostMatch());

    return simConn;
}

void ConnFilterProxyTest::checkSimRedirected(const FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, proxyId);
    ASSERT_TRUE(simConn.conn.proxied);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterAllowed);
}

void ConnFilterProxyTest::checkSimNotRedirected(const FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, proxyId);
    ASSERT_FALSE(simConn.conn.proxied);
}

TEST_F(ConnFilterProxyTest, connections)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    m_apps << askApp;
    writeConf();

    confFlags()->proxy_enabled = true;

    // The App's not proxied connection is blocked
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    ASSERT_EQ(conn.proxy_id, 1); // the App's proxy, which blocks it

    // The proxied one is filtered by the App
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_FALSE(conn.act.permit_hard);

    // The relay's one is permitted hard
    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);

    // The proxied ones of the App without a proxy are blocked
    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    ASSERT_EQ(conn.proxy_id, 1); // of its origin

    // The relay's one without its origin is blocked, not allowed as the Service's
    confFlags()->dns_forwarder_enabled = true;

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    conn.relay_unknown = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_RELAY_UNKNOWN);
    ASSERT_EQ(conn.proxy_id, 0);

    confFlags()->dns_forwarder_enabled = false;

    // The Service's own one isn't redirected: decided by its App without the proxy
    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_EQ(conn.proxy_id, 0);

    // The proxied connection is asked, the relay's one is permitted hard
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterAsk);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_TRUE(conn.app_asked);

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);
    ASSERT_FALSE(conn.app_asked);

    // Disabled proxies: the App's proxy isn't used
    confFlags()->proxy_enabled = false;

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.proxy_id, 0);

    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
}

TEST_F(ConnFilterProxyTest, skipped)
{
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;

    // Not redirected: the inbound, loopback and LAN ones
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connProxySkipped(conn, 1));

    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_TRUE(connProxySkipped(conn, 1));

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_TRUE(connProxySkipped(conn, 1));

    conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connProxySkipped(conn, 1));

    // ... the LAN ones unless the proxy takes them
    drvConf()->proxies.locals_mask = (1u << 1);

    conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connProxySkipped(conn, 1));

    conn = connFilterConn("192.168.1.1");
    ASSERT_FALSE(connProxySkipped(conn, 2));
}

TEST_F(ConnFilterProxyTest, zones)
{
    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;

    writeZone1("8.0.0.0/8");

    FORT_CONF_RULE_ZONES &zones = drvConf()->proxies.zones[0];

    // Only to the accepted Zones
    zones = { .accept_mask = connFilterZone1 };

    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("8.8.8.8")));
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("1.1.1.1")));

    // ... the others aren't blocked as not proxied: Direct by the App's proxy
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_EQ(conn.proxy_id, 1);
    ASSERT_FALSE(conn.proxied);

    // ... of the App without a proxy
    conn = connFilterConn("1.1.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.proxy_id, 0);

    // ... not the inbound and loopback ones, which the proxy doesn't take
    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.proxy_id, 0);

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.proxy_id, 0);

    // ... the accepted one is
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... of the proxy's own Zones only
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("1.1.1.1"), 2));

    // Not to the rejected Zones
    zones = { .reject_mask = connFilterZone1 };

    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8")));
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("1.1.1.1")));

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // ... the rejected one of both
    zones = { .accept_mask = connFilterZone1, .reject_mask = connFilterZone1 };

    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8")));

    // The Hosts Zone's IP
    writeZone1(""); // the Hosts Zone's addresses are added at runtime

    zones = { .accept_mask = connFilterZone1 };

    conn = connFilterConn("9.9.9.9");
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    conn.host_zones_mask = connFilterZone1;
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(conn));

    // The LAN is skipped before the Zones, unless the proxy takes it
    writeZone1("192.168.0.0/16");

    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("192.168.1.1")));

    drvConf()->proxies.locals_mask = (1u << 0);
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("192.168.1.1")));
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("192.168.1.1"), 2));
}

TEST_F(ConnFilterProxyTest, filterDisabled)
{
    confFlags()->proxy_enabled = true;
    confFlags()->filter_enabled = false;

    // Not blocked
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    // ... the proxied and relay's ones keep their flows' origins for the filter's enabling
    conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connFlagsFiltered(conn));

    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterProxyTest, relayAccept)
{
    confFlags()->proxy_enabled = true;
    confFlags()->filter_locals = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.udp_port4 = 1090;

    // The relay accepts the redirected ones on its port, even with the locals filtered
    FORT_CONF_META_CONN conn = connFilterConn("127.0.0.1", /*inbound=*/true);
    conn.is_loopback = true;
    conn.is_fort_service = true;
    conn.local_port = 1080;
    ASSERT_TRUE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_TRUE(conn.act.permit_hard);

    // ... not on another port
    conn.local_port = 1081;
    connAllowed("C:\\App\\allowed.exe", conn);
    ASSERT_FALSE(conn.act.permit_hard);

    // ... nor of another protocol
    conn.local_port = 1090;
    connAllowed("C:\\App\\allowed.exe", conn);
    ASSERT_FALSE(conn.act.permit_hard);

    // ... the UDP ones on its UDP port
    conn.ip_proto = IpProto_UDP;
    ASSERT_TRUE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_TRUE(conn.act.permit_hard);

    conn.local_port = 1080;
    connAllowed("C:\\App\\allowed.exe", conn);
    ASSERT_FALSE(conn.act.permit_hard);

    // ... nor of another IP version
    conn.ip_proto = IpProto_TCP;
    conn.isIPv6 = true;
    conn.flow_ip6 = true;
    connAllowed("C:\\App\\allowed.exe", conn);
    ASSERT_FALSE(conn.act.permit_hard);
}

TEST_F(ConnFilterProxyTest, localNetwork)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.setAction(App::ActionBlock);

    m_apps << blockedApp;
    writeConf();

    confFlags()->proxy_enabled = true;

    // The relay's LAN one is decided by the App's proxy, not allowed as Local Network
    FORT_CONF_META_CONN conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // The relay's one without its origin to the LAN proxy is blocked
    conn = connFilterConn("192.168.1.1");
    conn.is_fort_service = true;
    conn.relay_unknown = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_RELAY_UNKNOWN);

    // The proxied LAN one is filtered by its App, not by the INET addresses
    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // Block LAN blocks them too
    confFlags()->block_lan_traffic = true;

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);

    confFlags()->block_lan_traffic = false;

    // The not proxied LAN one is allowed, when the proxy doesn't take the LAN
    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    // ... else blocked
    drvConf()->proxies.locals_mask = (1u << 1);

    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... unless of the App with another proxy or none, or inbound
    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterAllowed);

    conn = connFilterConn("192.168.1.1", /*inbound=*/true);
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 2), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterProxyTest, filterLocalhost)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.setAction(App::ActionBlock);

    m_apps << blockedApp;
    writeConf();

    confFlags()->proxy_enabled = true;
    drvConf()->proxies.loopback_mask = (1u << 0);

    const auto loopbackConn = [](bool inbound = false) {
        FORT_CONF_META_CONN conn = connFilterConn("127.0.0.1", inbound);
        conn.is_loopback = true;
        return conn;
    };

    // The App's outbound loopback is filtered by the App, even with the Local Network allowed
    FORT_CONF_META_CONN conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_TRUE(conn.loopback_app_decided);

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // ... as without the proxies, when its proxy doesn't filter it or none
    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 2), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);
    ASSERT_FALSE(conn.loopback_app_decided);

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 0), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // ... the inbound one too
    conn = loopbackConn(/*inbound=*/true);
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // The DNS Forwarder asked by the loopback is allowed hard
    confFlags()->dns_forwarder_enabled = true;

    conn = loopbackConn();
    conn.remote_port = 53;
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_TRUE(conn.act.permit_hard);

    // The proxies disabled: not filtered
    confFlags()->proxy_enabled = false;

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    confFlags()->proxy_enabled = true;

    // The filter disabled: not filtered
    confFlags()->filter_enabled = false;

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);
    ASSERT_FALSE(conn.loopback_app_decided);

    confFlags()->filter_enabled = true;

    // The locals filtered: the App's loopback is filtered by the App, else as the Local Network
    confFlags()->filter_locals = true;

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 2), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    confFlags()->filter_local_net = true;

    conn = loopbackConn();
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterProxyTest, icmp)
{
    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.udp_port4 = 1090;
    drvConf()->proxies.udp_mask = (1u << 0);

    // The App's ICMP one isn't redirected: blocked as not proxied
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_ICMP;
    conn.remote_port = 8;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    const FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... its LAN one is allowed, when the proxy doesn't take the LAN
    conn = connFilterConn("192.168.1.1");
    conn.ip_proto = IpProto_ICMP;
    conn.remote_port = 8;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterProxyTest, ipv6NotProxied)
{
    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port6 = 1081;
    drvConf()->proxies.relay_ports.udp_port6 = 1091;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.udp_mask = (1u << 0) | (1u << 1);
    drvConf()->proxies.ipv6_mask = (1u << 1);

    const auto ipv6Conn = [](const char *ip, UCHAR ipProto = IpProto_TCP) {
        FORT_CONF_META_CONN conn = connFilterSystemConn(ip, ipProto, 80);
        conn.process_id = 0;
        return conn;
    };

    // The App's IPv6 one isn't redirected, when its proxy doesn't take IPv6: blocked as not proxied
    FORT_CONF_META_CONN conn = ipv6Conn("2001:4860:4860::8888");
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... of UDP too
    conn = ipv6Conn("2001:4860:4860::8888", IpProto_UDP);
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... its LAN one is allowed, when the proxy doesn't take the LAN
    conn = ipv6Conn("fd00::1");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    // The IPv4 one is redirected
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("8.8.8.8")));

    // The IPv6 one is redirected to another proxy, which takes IPv6
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(ipv6Conn("2001:4860:4860::8888"), 2));
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(ipv6Conn("2001:4860:4860::8888", IpProto_UDP), 2));
}

TEST_F(ConnFilterProxyTest, dualStackRelay)
{
    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.tcp_port6 = 1081;
    drvConf()->proxies.relay_ports.udp_port4 = 1090;
    drvConf()->proxies.relay_ports.udp_port6 = 1091;
    drvConf()->proxies.udp_mask = (1u << 0);

    const auto dualStackConn = [](const char *ip) {
        FORT_CONF_META_CONN conn = connFilterConn(ip);
        conn.flow_ip6 = true;
        return conn;
    };

    // The dual-stack socket's IPv4 one goes to the IPv6 relay, the proxy doesn't take IPv6
    FORT_CONF_META_CONN ip4Conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connRelayPort(ip4Conn, 1), 1080);

    FORT_CONF_META_CONN conn = dualStackConn("8.8.8.8");
    ASSERT_EQ(connRelayPort(conn, 1), 1081);

    // ... of UDP too
    FORT_CONF_META_CONN udpConn = conn;
    udpConn.ip_proto = IpProto_UDP;
    udpConn.remote_port = 53;
    ASSERT_EQ(connRelayPort(udpConn, 1), 1091);

    // ... its LAN one isn't redirected
    FORT_CONF_META_CONN lanConn = dualStackConn("192.168.1.1");
    ASSERT_EQ(connRelayPort(lanConn, 1), 0);

    // No IPv6 relay: it isn't redirected, the IPv4 socket's one is
    drvConf()->proxies.relay_ports.tcp_port6 = 0;
    ASSERT_EQ(connRelayPort(conn, 1), 0);
    ASSERT_EQ(connRelayPort(ip4Conn, 1), 1080);
}

TEST_F(ConnFilterProxyTest, decidedFirst)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 1 };

    m_apps << askApp << ruleApp;
    writeConf();

    writeRules(TestRuleList({ { .blocked = true, .ruleId = 1, .ruleText = "1.1.1.1" } }));

    confFlags()->proxy_enabled = true;

    // The not proxied connection blocked by the App's Rule keeps the Rule's reason
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    conn.ip_proto = IpProto_UDP;
    ASSERT_EQ(connProxyFilter("C:\\App\\rule.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    // ... its allowed one is blocked as not proxied
    conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_UDP;
    ASSERT_EQ(connProxyFilter("C:\\App\\rule.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the same in the Filter Simulator
    FilterSimConn simConn = connSimulated("C:\\App\\rule.exe", connFilterConn("1.1.1.1"), 1);
    ASSERT_FALSE(simConn.conn.proxied);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(simConn.conn.rule_id, 1);

    // The not proxied asked one, which may be redirected, isn't asked: blocked as not proxied
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // The relay's asked one of the App without a proxy is blocked
    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    ASSERT_FALSE(conn.act.permit_hard);

    // The relay's one without its origin isn't asked
    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    conn.relay_unknown = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_RELAY_UNKNOWN);
}

TEST_F(ConnFilterProxyTest, ignored)
{
    setFilterMode(FirewallConf::ModeIgnore);

    confFlags()->proxy_enabled = true;

    // The unknown App without a proxy, or skipped by its proxy, is ignored
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 0), DriverCommon::ConnFilterIgnored);

    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 1), DriverCommon::ConnFilterIgnored);

    // ... the one not going by its proxy is blocked
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    ASSERT_TRUE(conn.app_ignored);

    // ... the proxied and the relay's ones are allowed
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);

    // ... unless of another proxy
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the Service's own one is ignored
    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\unknown.exe", conn, 1), DriverCommon::ConnFilterIgnored);
}

TEST_F(ConnFilterProxyTest, askAllowed)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    m_apps << askApp;
    writeConf();

    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.udp_port4 = 1090;
    drvConf()->proxies.udp_mask = (1u << 0);

    // The asked connection, which isn't redirected to its App's proxy, is blocked as not proxied
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_UDP;
    conn.remote_port = 443;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... of the proxy without the relay's port
    drvConf()->proxies.relay_ports.tcp_port4 = 0;

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    drvConf()->proxies.relay_ports.tcp_port4 = 1080;

    // ... allowed by the user after its App got the proxy
    conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_UDP;
    conn.remote_port = 443;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 0), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(connAskAllowed("C:\\App\\ask.exe", conn, 1, FORT_CONN_REASON_ASK_ALLOWED));
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the UDP socket's other destination, which may be redirected, but isn't
    conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_UDP;
    conn.remote_port = 53;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the TCP one, which may be redirected, but isn't
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // The proxied one is allowed
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(connAskAllowed("C:\\App\\ask.exe", conn, 1, FORT_CONN_REASON_ASK_ALLOWED));
    ASSERT_FALSE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ASK_ALLOWED);

    // The one of the App without a proxy is allowed
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 0), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(connAskAllowed("C:\\App\\ask.exe", conn, 0, FORT_CONN_REASON_ASK_ALLOWED));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ASK_ALLOWED);
}

TEST_F(ConnFilterProxyTest, redirectLost)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);

    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.setAction(App::ActionBlock);

    m_apps << askApp << blockedApp;
    writeConf();

    confFlags()->proxy_enabled = true;

    FORT_CONF_META_CONN lostConn = connFilterConn("8.8.8.8");
    lostConn.ip_proto = IpProto_UDP;
    lostConn.redirect_lost = true;
    lostConn.proxy_id = 1;

    // The connection, which the relay drops, is blocked
    FORT_CONF_META_CONN conn = lostConn;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_REDIRECT_LOST);
    ASSERT_EQ(conn.proxy_id, 1);

    // ... of the App, whose proxy was removed after the redirect: it isn't direct
    conn = lostConn;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_REDIRECT_LOST);
    ASSERT_EQ(conn.proxy_id, 1); // of its origin

    // ... to the allowed LAN address
    confFlags()->filter_local_net = false;

    conn = lostConn;
    conn.remote_ip = connFilterConn("192.168.1.1").remote_ip;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_REDIRECT_LOST);

    // ... isn't asked
    conn = lostConn;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_REDIRECT_LOST);

    // The one blocked by its App keeps its reason
    conn = lostConn;
    ASSERT_EQ(connProxyFilter("C:\\App\\blocked.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterProxyTest, relayReauth)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.setAction(App::ActionBlock);

    m_apps << blockedApp;
    writeConf();

    confFlags()->proxy_enabled = true;

    FORT_CONF_META_CONN relayConn = connFilterConn("8.8.8.8");
    relayConn.proxy_relay = true;
    relayConn.proxy_id = 1;

    // The reauthorized relay's flow isn't blocked: of the blocked App
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\blocked.exe", relayConn, 1));

    // ... of the App without a proxy
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\allowed.exe", relayConn, 0));

    // ... of the exited client's process
    FORT_CONF_META_CONN unknownConn = connFilterConn("8.8.8.8");
    unknownConn.is_fort_service = true;
    unknownConn.relay_unknown = true;
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\allowed.exe", unknownConn, 0));

    // ... with the proxies disabled
    confFlags()->proxy_enabled = false;
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\allowed.exe", relayConn, 1));
    confFlags()->proxy_enabled = true;

    // ... with Block All
    confFlags()->block_traffic = true;
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\allowed.exe", relayConn, 1));
}

TEST_F(ConnFilterProxyTest, proxyChanged)
{
    confFlags()->proxy_enabled = true;

    // The proxied flow of another proxy than the App's one is blocked
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 2), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the relay's one too, but its reauthorized flow is kept till its close
    FORT_CONF_META_CONN relayConn = connFilterConn("8.8.8.8");
    relayConn.proxy_relay = true;
    relayConn.proxy_id = 1;
    ASSERT_NO_FATAL_FAILURE(checkRelayReauthKept("C:\\App\\allowed.exe", relayConn, 2));

    // The logged proxied connection is simulated by the App's current proxy
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    const FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, 2);
    ASSERT_EQ(simConn.conn.proxy_id, 2);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterProxyTest, fortServiceHttp3)
{
    writeConf({ .dnsHttp3Ips = { "8.8.8.8" } });

    confFlags()->proxy_enabled = true;
    confFlags()->dns_forwarder_enabled = true;

    // The System's QUIC to the DNS Forwarder's HTTP/3 servers isn't blocked by its proxy
    FORT_CONF_META_CONN conn = connFilterSystemConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("System", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER);

    // ... its other QUIC allowed by the Filter Mode is
    setFilterMode(FirewallConf::ModeAllowAll);

    conn = connFilterSystemConn("8.8.4.4");
    ASSERT_EQ(connProxyFilter("System", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
}

TEST_F(ConnFilterProxyTest, simulateRedirect)
{
    confFlags()->proxy_enabled = true;
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.udp_port4 = 1090;

    // The App's outbound TCP connection is redirected: proxied, filtered by the App
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(conn));

    FilterSimConn simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROGRAM);

    // The UDP one is redirected, when the proxy takes UDP
    conn = connFilterConn("8.8.8.8");
    conn.ip_proto = IpProto_UDP;

    drvConf()->proxies.udp_mask = (1u << 0);
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(conn));

    simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROGRAM);

    // ... not of QUIC: blocked as not proxied
    FORT_CONF_META_CONN quicConn = conn;
    quicConn.remote_port = 443;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(quicConn));

    simConn = connSimulated("C:\\App\\allowed.exe", quicConn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... not without the relay's UDP port: blocked as not proxied
    drvConf()->proxies.relay_ports.udp_port4 = 0;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    drvConf()->proxies.relay_ports.udp_port4 = 1090;

    // Not redirected: of UDP, when the proxy doesn't take it; blocked as not proxied
    drvConf()->proxies.udp_mask = 0;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // ... the inbound, loopback and the Service's ones
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8", /*inbound=*/true)));

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    // ... of the App without a proxy
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8"), 0));

    // ... of the LAN, unless the proxy takes it
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("192.168.1.1")));

    drvConf()->proxies.locals_mask = (1u << 0);
    ASSERT_NO_FATAL_FAILURE(checkSimRedirected(connFilterConn("192.168.1.1")));

    simConn = connSimulated("C:\\App\\allowed.exe", connFilterConn("192.168.1.1"), 1);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROGRAM);

    // ... of the IP version without the relay
    drvConf()->proxies.ipv6_mask = (1u << 0);
    conn = connFilterConn("8.8.8.8");
    conn.isIPv6 = true;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(conn));

    drvConf()->proxies.relay_ports.tcp_port4 = 0;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8")));
    drvConf()->proxies.relay_ports.tcp_port4 = 1080;

    // ... with the proxies disabled
    confFlags()->proxy_enabled = false;
    ASSERT_NO_FATAL_FAILURE(checkSimNotRedirected(connFilterConn("8.8.8.8")));

    // The proxied flow stays proxied: blocked by the disabled proxies
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    conn.proxy_id = 1;
    simConn = connSimulated("C:\\App\\allowed.exe", conn, 1);
    ASSERT_TRUE(simConn.conn.proxied);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(simConn.conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
}

TEST_F(ConnFilterProxyTest, dnsClient)
{
    setFilterMode(FirewallConf::ModeAllowAll);

    confFlags()->proxy_enabled = true;
    drvConf()->proxies.unknown_app_proxy_id = 1;
    drvConf()->proxies.relay_ports = { .tcp_port4 = 1080, .udp_port4 = 1090 };
    drvConf()->proxies.udp_mask = (1u << 0);

    const QString dnsClientPath = FileUtil::svcHostServicePath("Dnscache");

    FORT_CONF_META_CONN dnsConn = connFilterConn("8.8.8.8");
    dnsConn.ip_proto = IpProto_UDP;
    dnsConn.remote_port = 53;

    const auto simulated = [&](const QString &appPath, const FORT_CONF_META_CONN &conn,
                                   quint8 selectedProxyId = 0) {
        FilterSimConn simConn;
        simConn.appPath = appPath;
        simConn.conn = conn;

        const DriverCommon::ConnPaths paths(simConn.conn, appPath, appPath);

        FORT_CONF_APP_FIND_RESULT app = confAppFind(appPath);
        if (selectedProxyId != 0) {
            app.data.flags.proxy_unset = false;
            app.data.proxy_id = selectedProxyId;
        }

        FilterSimulator::simulateConn(connFilterConf(), simConn, app, HostMatch());

        return simConn;
    };

    // The UDP query by the Default proxy of all programs goes directly
    FilterSimConn simConn = simulated(dnsClientPath, dnsConn);
    ASSERT_FALSE(simConn.conn.proxied);
    ASSERT_EQ(simConn.result, DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(simConn.conn.proxy_id, 1); // the proxy, which skips it

    // ... also when the proxy doesn't take UDP
    drvConf()->proxies.udp_mask = 0;
    ASSERT_EQ(simulated(dnsClientPath, dnsConn).result, DriverCommon::ConnFilterAllowed);
    drvConf()->proxies.udp_mask = (1u << 0);

    // ... not by the selected proxy
    ASSERT_TRUE(simulated(dnsClientPath, dnsConn, 1).conn.proxied);

    // ... nor of another program or service
    ASSERT_TRUE(simulated("C:\\App\\unknown.exe", dnsConn).conn.proxied);
    ASSERT_TRUE(simulated(FileUtil::svcHostServicePath("Dnscachx"), dnsConn).conn.proxied);

    // ... nor to another port or by TCP
    FORT_CONF_META_CONN conn = dnsConn;
    conn.remote_port = 5353;
    ASSERT_TRUE(simulated(dnsClientPath, conn).conn.proxied);

    conn = dnsConn;
    conn.ip_proto = IpProto_TCP;
    ASSERT_TRUE(simulated(dnsClientPath, conn).conn.proxied);
}

TEST_F(ConnFilterProxyTest, netProxyId)
{
    // None while the proxies are disabled
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connNetProxyId(conn, 1), 0);

    confFlags()->proxy_enabled = true;

    // The App's proxy takes its outbound connection, without the relay's ports
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connNetProxyId(conn, 1), 1);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connNetProxyId(conn, 0), 0);

    // ... not the inbound, loopback, Service's and LAN ones
    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_EQ(connNetProxyId(conn, 1), 0);

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_EQ(connNetProxyId(conn, 1), 0);

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_EQ(connNetProxyId(conn, 1), 0);

    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connNetProxyId(conn, 1), 0);
    ASSERT_TRUE(conn.is_local_net);

    // ... the LAN ones of the proxy taking them
    drvConf()->proxies.locals_mask = (1u << 0);

    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connNetProxyId(conn, 1), 1);

    conn = connFilterConn("192.168.1.1");
    ASSERT_EQ(connNetProxyId(conn, 2), 0);

    // The proxy's Zones aren't checked
    writeZone1("8.0.0.0/8");
    drvConf()->proxies.zones[0] = { .reject_mask = connFilterZone1 };

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connNetProxyId(conn, 1), 1);
}

TEST_F(ConnFilterProxyTest, zonesNameSkipped)
{
    constexpr quint32 zone2 = (1u << 1);

    FORT_CONF_PROXIES proxies = {};
    FORT_CONF_RULE_ZONES &zones = proxies.zones[0];

    // Without Zones: any name
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, 0));
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1));

    // Only to the accepted Zones: the name not of them, or of no Hosts Zone, is skipped
    zones = { .accept_mask = connFilterZone1 };

    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1));
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1 | zone2));
    ASSERT_TRUE(DriverCommon::proxyZonesNameSkipped(proxies, 1, zone2));
    ASSERT_TRUE(DriverCommon::proxyZonesNameSkipped(proxies, 1, 0));

    // ... of the proxy's own Zones only
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 2, 0));

    // Not to the rejected Zones
    zones = { .reject_mask = connFilterZone1 };

    ASSERT_TRUE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1));
    ASSERT_TRUE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1 | zone2));
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, zone2));
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, 0));

    // ... the rejected first
    zones = { .accept_mask = connFilterZone1 | zone2, .reject_mask = zone2 };

    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 1, connFilterZone1));
    ASSERT_TRUE(DriverCommon::proxyZonesNameSkipped(proxies, 1, zone2));

    // No proxy
    ASSERT_FALSE(DriverCommon::proxyZonesNameSkipped(proxies, 0, connFilterZone1));
}

TEST_F(ConnFilterProxyTest, dnsClientQuery)
{
    const auto isQuery = [](const QString &serviceName, quint8 ipProto, quint16 remotePort,
                                 bool localNet = false) {
        return ConnListModel::directProxyRoute(
                       FileUtil::svcHostServicePath(serviceName), ipProto, remotePort, localNet)
                == ConnListModel::ProxyRouteDirectDns;
    };

    ASSERT_TRUE(isQuery("Dnscache", IpProto_UDP, 53));
    ASSERT_TRUE(isQuery("dnscache", IpProto_UDP, 53));

    ASSERT_FALSE(isQuery("Dnscachx", IpProto_UDP, 53));
    ASSERT_FALSE(isQuery("Dnscache", IpProto_TCP, 53));
    ASSERT_FALSE(isQuery("Dnscache", IpProto_UDP, 5353));
    ASSERT_FALSE(isQuery("Dnscache", IpProto_UDP, 53, /*localNet=*/true));
}
