#pragma once

#include "tst_connfilter.h"

class ConnFilterProxyTest : public ConnFilterTest
{
protected:
    bool connProxySkipped(FORT_CONF_META_CONN &conn, quint8 proxyId);
    DriverCommon::ConnFilterResult connProxyFilter(
            const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId);
    void checkRelayReauthKept(
            const QString &appPath, const FORT_CONF_META_CONN &relayConn, quint8 proxyId);
};

bool ConnFilterProxyTest::connProxySkipped(FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    const FORT_CONF_CONN_FILTER filter = confConnFilter();

    return fort_conf_conn_proxy_skipped(&filter, &conn, proxyId);
}

DriverCommon::ConnFilterResult ConnFilterProxyTest::connProxyFilter(
        const QString &appPath, FORT_CONF_META_CONN &conn, quint8 proxyId)
{
    FORT_CONF_APP_FIND_RESULT app = confAppFind(appPath);
    app.data.proxy_id = proxyId;

    return DriverCommon::confConnFilter(connFilterConf(), &conn, app);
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

    // The proxied one is filtered by the App
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_FALSE(conn.act.permit_hard);

    // The relay's one is permitted hard
    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);

    // The proxied ones of the App without a proxy are blocked
    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // The relay's one without its origin is blocked, not allowed as the Service's
    confFlags()->dns_forwarder_enabled = true;

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    conn.relay_unknown = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_RELAY_UNKNOWN);

    confFlags()->dns_forwarder_enabled = false;

    // Not redirected: the inbound, loopback and LAN ones
    conn = connFilterConn("8.8.8.8");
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

    // The proxied connection isn't asked
    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\ask.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    ASSERT_FALSE(conn.app_asked);

    // Disabled proxies: the App's proxy isn't used
    confFlags()->proxy_enabled = false;

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    conn = connFilterConn("8.8.8.8");
    conn.proxied = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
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
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("8.8.8.8");
    conn.proxy_relay = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
}

TEST_F(ConnFilterProxyTest, relayAccept)
{
    confFlags()->proxy_enabled = true;
    confFlags()->filter_locals = true;
    drvConf()->proxies.relay_ports.port4 = 1080;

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

    // ... nor of another IP version
    conn.local_port = 1080;
    conn.isIPv6 = true;
    connAllowed("C:\\App\\allowed.exe", conn);
    ASSERT_FALSE(conn.act.permit_hard);
}

TEST_F(ConnFilterProxyTest, localNetwork)
{
    confFlags()->proxy_enabled = true;

    // The relay's LAN one is decided by the App's proxy, not allowed as Local Network
    FORT_CONF_META_CONN conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY);
    ASSERT_TRUE(conn.act.permit_hard);

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // The relay's one without its origin to the LAN proxy is blocked
    conn = connFilterConn("192.168.1.1");
    conn.is_fort_service = true;
    conn.relay_unknown = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_RELAY_UNKNOWN);

    // The proxied LAN one is allowed by its App's proxy, not filtered by the INET addresses
    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 1), DriverCommon::ConnFilterAllowed);

    conn = connFilterConn("192.168.1.1");
    conn.proxied = true;
    ASSERT_EQ(connProxyFilter("C:\\App\\allowed.exe", conn, 0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

    // Block LAN blocks them too
    confFlags()->block_lan_traffic = true;

    conn = connFilterConn("192.168.1.1");
    conn.proxy_relay = true;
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

TEST_F(ConnFilterProxyTest, relayReauth)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.setAction(App::ActionBlock);

    m_apps << blockedApp;
    writeConf();

    confFlags()->proxy_enabled = true;

    FORT_CONF_META_CONN relayConn = connFilterConn("8.8.8.8");
    relayConn.proxy_relay = true;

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
