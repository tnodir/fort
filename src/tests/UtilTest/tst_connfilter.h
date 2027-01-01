#pragma once

#include <googletest.h>

#include <common/fortconf_conn.h>
#include <common/fortdef.h>

#include <conf/addressgroup.h>
#include <conf/app.h>
#include <conf/filtersimulator.h>
#include <conf/firewallconf.h>
#include <conf/group.h>
#include <conf/rule.h>
#include <driver/drivercommon.h>
#include <manager/envmanager.h>
#include <util/conf/confbuffer.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/netformatutil.h>

#include "testconfwalkers.h"

namespace {

inline constexpr quint32 connFilterZone1 = (1u << 0);

inline constexpr FORT_CONF_CONN_FILTER_FUNCS connFilterNoFuncs = {}; // without Zones

FORT_CONF_META_CONN connFilterConn(const char *ip, bool inbound = false)
{
    return {
        .inbound = inbound,
        .ip_proto = IpProto_TCP,
        .remote_port = 80,
        .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
    };
}

FORT_CONF_META_CONN connFilterSystemConn(
        const char *ip, UCHAR ipProto = IpProto_UDP, UINT16 port = 443)
{
    FORT_CONF_META_CONN conn = connFilterConn(ip);
    bool isIPv6 = false;
    NetFormatUtil::textToIp(ip, conn.remote_ip, isIPv6);
    conn.isIPv6 = isIPv6;
    conn.flow_ip6 = isIPv6;
    conn.process_id = FORT_SYSTEM_PROCESS_ID;
    conn.ip_proto = ipProto;
    conn.remote_port = port;
    return conn;
}

}

class ConnFilterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

protected:
    PFORT_CONF drvConf();
    PFORT_CONF_FLAGS confFlags();

    void setFilterMode(FirewallConf::FilterMode mode);

    void writeConf(const ConfDriverState &state = {});
    void writeRules(const TestRuleList &rules);
    void writeGroups(const QList<Group> &groups, quint32 activeMask);
    void writeZone1(const QString &text);

    FORT_CONF_CONN_FILTER confConnFilter();
    bool connFlagsFiltered(FORT_CONF_META_CONN &conn);
    DriverCommon::ConnFilterConf connFilterConf(
            const QVector<quint64> *hostNameIds = nullptr) const;
    FORT_CONF_APP_FIND_RESULT confAppFind(
            const QString &appPath, const FORT_APP_FILE &file = {}) const;
    DriverCommon::ConnFilterResult connFilter(const QString &appPath, FORT_CONF_META_CONN &conn,
            const QVector<quint64> *hostNameIds = nullptr);
    // The connection of the process of the path, of the Program's App
    DriverCommon::ConnFilterResult connFilterProc(const QString &appPath, const QString &procPath,
            FORT_CONF_META_CONN &conn, const QVector<quint64> *hostNameIds = nullptr);
    bool connAllowed(const QString &appPath, FORT_CONF_META_CONN &conn,
            const QVector<quint64> *hostNameIds = nullptr);
    bool connHostDependent(const QString &appPath, const HostMatch &allHostMatch);

protected:
    QList<App> m_apps;
    QList<quint16> m_trustedPublisherIds;

    FirewallConf m_conf;

    ConfBuffer m_confBuf;
    ConfBuffer m_zonesBuf;
    ConfBuffer m_rulesBuf;
    ConfBuffer m_groupsBuf;
};

void ConnFilterTest::SetUp()
{
    m_conf.setupDefaultAddressGroups(); // the Internet excludes the local networks

    m_apps = {
        wildcardApp("C:\\App\\allowed.exe"),
    };

    writeConf();
}

void ConnFilterTest::TearDown() { }

PFORT_CONF ConnFilterTest::drvConf()
{
    return PFORT_CONF(m_confBuf.data() + DriverCommon::confIoConfOff());
}

PFORT_CONF_FLAGS ConnFilterTest::confFlags()
{
    return &drvConf()->flags;
}

void ConnFilterTest::setFilterMode(FirewallConf::FilterMode mode)
{
    PFORT_CONF_FLAGS flags = confFlags();

    flags->allow_all_new = (mode == FirewallConf::ModeAutoLearn);
    flags->ask_to_connect = (mode == FirewallConf::ModeAskToConnect);
    flags->app_block_all = (mode == FirewallConf::ModeBlockAll);
    flags->app_allow_all = (mode == FirewallConf::ModeAllowAll);
}

void ConnFilterTest::writeConf(const ConfDriverState &state)
{
    EnvManager envManager;
    const TestApps apps(m_apps, m_trustedPublisherIds);

    m_conf.resetEdited(FirewallConf::AllEdited);

    if (!m_confBuf.writeConf(m_conf, &apps, &envManager, state)) {
        qCritical() << "Error:" << m_confBuf.errorMessage();
        Q_UNREACHABLE();
    }
}

void ConnFilterTest::writeRules(const TestRuleList &rules)
{
    if (!m_rulesBuf.writeRules(rules)) {
        qCritical() << "Error:" << m_rulesBuf.errorMessage();
        Q_UNREACHABLE();
    }
}

void ConnFilterTest::writeGroups(const QList<Group> &groups, quint32 activeMask)
{
    m_groupsBuf.writeGroups(TestGroupList(groups), activeMask);
}

void ConnFilterTest::writeZone1(const QString &text)
{
    IpRange ipRange;
    if (!ipRange.fromText(text)) {
        qCritical() << "Error:" << ipRange.errorLineAndMessageDetails();
        Q_UNREACHABLE();
    }

    ConfBuffer zoneBuf;
    zoneBuf.writeZone(ipRange);

    const QList<QByteArray> zonesData = { zoneBuf.buffer() };

    m_zonesBuf.writeZones(connFilterZone1, connFilterZone1, zoneBuf.buffer().size(), zonesData);
}

FORT_CONF_CONN_FILTER ConnFilterTest::confConnFilter()
{
    return {
        .conf_flags = *confFlags(),
        .conf = drvConf(),
        .funcs = &connFilterNoFuncs,
    };
}

bool ConnFilterTest::connFlagsFiltered(FORT_CONF_META_CONN &conn)
{
    const FORT_CONF_CONN_FILTER filter = confConnFilter();

    return fort_conf_conn_flags_filtered(&filter, &conn);
}

DriverCommon::ConnFilterConf ConnFilterTest::connFilterConf(
        const QVector<quint64> *hostNameIds) const
{
    return {
        .drvConfIo = m_confBuf.data(),
        .drvZones = m_zonesBuf.dataOrNull(),
        .drvRules = m_rulesBuf.dataOrNull(),
        .drvGroups = m_groupsBuf.dataOrNull(),
        .hostNameIds = hostNameIds,
    };
}

FORT_CONF_APP_FIND_RESULT ConnFilterTest::confAppFind(
        const QString &appPath, const FORT_APP_FILE &file) const
{
    const char *drvConf = m_confBuf.data() + DriverCommon::confIoConfOff();

    return DriverCommon::confAppFileFind(
            drvConf, appPath, DriverCommon::confAppFind(drvConf, appPath), file);
}

DriverCommon::ConnFilterResult ConnFilterTest::connFilter(
        const QString &appPath, FORT_CONF_META_CONN &conn, const QVector<quint64> *hostNameIds)
{
    return connFilterProc(appPath, appPath, conn, hostNameIds);
}

DriverCommon::ConnFilterResult ConnFilterTest::connFilterProc(const QString &appPath,
        const QString &procPath, FORT_CONF_META_CONN &conn, const QVector<quint64> *hostNameIds)
{
    const DriverCommon::ConnPaths paths(conn, appPath, procPath);

    return DriverCommon::confConnFilter(connFilterConf(hostNameIds), &conn, confAppFind(appPath));
}

bool ConnFilterTest::connAllowed(
        const QString &appPath, FORT_CONF_META_CONN &conn, const QVector<quint64> *hostNameIds)
{
    return connFilter(appPath, conn, hostNameIds) == DriverCommon::ConnFilterAllowed;
}

bool ConnFilterTest::connHostDependent(const QString &appPath, const HostMatch &allHostMatch)
{
    FilterSimConn simConn;
    simConn.conn = connFilterConn("9.9.9.9");
    simConn.result = connFilter(appPath, simConn.conn);

    return FilterSimulator::isConnHostDependent(
            connFilterConf(), simConn, confAppFind(appPath), allHostMatch);
}

TEST_F(ConnFilterTest, filterDisabled)
{
    confFlags()->filter_enabled = false;

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // Collect the traffic
    confFlags()->log_stat_no_filter = true;

    conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.is_local_net);
}

TEST_F(ConnFilterTest, blockTraffic)
{
    confFlags()->block_traffic = true;

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);
}

TEST_F(ConnFilterTest, localNetwork)
{
    // Not filtered
    FORT_CONF_META_CONN conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.is_local_net);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // Filtered
    confFlags()->filter_local_net = true;

    conn = connFilterConn("192.168.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // Block LAN, except the filtered loopback
    confFlags()->filter_locals = true;
    confFlags()->filter_local_net = false;
    confFlags()->block_lan_traffic = true;

    conn = connFilterConn("192.168.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));

    conn = connFilterConn("192.168.1.1");
    conn.is_loopback = true;
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
}

TEST_F(ConnFilterTest, localAddresses)
{
    // Allowed without the Conf
    FORT_CONF_META_CONN conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // Not filtered as the Local Network
    confFlags()->filter_local_net = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    confFlags()->filter_local_net = false;

    conn = connFilterConn("255.255.255.255");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.is_broadcast);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // Blocked
    confFlags()->block_traffic = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));

    conn = connFilterConn("255.255.255.255");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));

    confFlags()->block_traffic = false;
    confFlags()->block_lan_traffic = true;

    conn = connFilterConn("255.255.255.255");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));

    // Filtered as the Local Network
    confFlags()->block_lan_traffic = false;
    confFlags()->filter_locals = true;
    confFlags()->filter_local_net = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.is_local_net);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // The DNS Forwarder asked by the loopback: allowed without the Conf
    confFlags()->dns_forwarder_enabled = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    conn.remote_port = 53;
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.act.permit_hard);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER_QUERY);

    conn = {
        .isIPv6 = true,
        .flow_ip6 = true,
        .is_loopback = true,
        .ip_proto = IpProto_UDP,
        .remote_port = 53,
        .remote_ip = { .v6 = NetFormatUtil::textToIp6("::1") },
    };
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_TRUE(conn.act.permit_hard);

    // Not the DNS port: filtered
    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_FALSE(conn.act.permit_hard);

    // Another local DNS server: filtered
    conn = connFilterConn("127.0.0.2");
    conn.is_loopback = true;
    conn.remote_port = 53;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_FALSE(conn.act.permit_hard);

    // Blocked
    confFlags()->block_traffic = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    conn.remote_port = 53;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
}

TEST_F(ConnFilterTest, dnsQueryLogged)
{
    const auto queryLogged = [&](const char *ip, UINT16 port = 53, bool isReauth = false) {
        FORT_CONF_META_CONN conn = connFilterConn(ip);
        conn.is_loopback = true;
        conn.remote_port = port;

        if (!connAllowed("C:\\App\\unknown.exe", conn))
            return false;

        conn.is_reauth = isReauth; // reset by the filter

        return bool(fort_conf_conn_dns_query_logged(&conn, *confFlags()));
    };

    // Not logged by default
    ASSERT_FALSE(m_conf.logDnsQueries());

    confFlags()->dns_forwarder_enabled = true;
    ASSERT_FALSE(queryLogged("127.0.0.1"));

    // Logged by the option, with the locals filtered or not
    m_conf.setLogDnsQueries(true);
    writeConf({ .isService = true });
    ASSERT_FALSE(queryLogged("127.0.0.1")); // the DNS Forwarder is disabled

    confFlags()->dns_forwarder_enabled = true;
    ASSERT_TRUE(queryLogged("127.0.0.1"));

    confFlags()->filter_locals = true;
    ASSERT_TRUE(queryLogged("127.0.0.1"));

    // Once
    ASSERT_FALSE(queryLogged("127.0.0.1", 53, /*isReauth=*/true));

    // Not the DNS Forwarder's address or port
    confFlags()->filter_locals = false;
    ASSERT_FALSE(queryLogged("127.0.0.2"));
    ASSERT_FALSE(queryLogged("127.0.0.1", 80));

    // Not with the filter disabled
    confFlags()->filter_enabled = false;
    ASSERT_FALSE(queryLogged("127.0.0.1"));
}

TEST_F(ConnFilterTest, blockInetTraffic)
{
    confFlags()->block_inet_traffic = true;

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_FALSE(conn.is_local_net);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    // LAN is not blocked
    conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));

    // The filtered broadcast out of LAN is checked further
    m_conf.lanAddressGroup()->setExcludeText(QString());
    writeConf();

    confFlags()->filter_locals = true;
    confFlags()->block_inet_traffic = true;

    conn = connFilterConn("255.255.255.255");
    ASSERT_TRUE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_FALSE(conn.is_local_net);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, inetAddresses)
{
    m_conf.inetAddressGroup()->setExcludeText("8.8.8.0/24");
    writeConf();

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_BLOCK_INET);

    conn = connFilterConn("8.8.4.4");
    ASSERT_TRUE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, allowInetAddresses)
{
    AddressGroup *inetGroup = m_conf.inetAddressGroup();
    inetGroup->setIncludeText("8.8.8.0/24");
    inetGroup->setExcludeText("8.8.8.4");
    inetGroup->setIncludeZones(connFilterZone1);
    writeConf();

    writeZone1("1.1.1.1");

    // Allowed for any program
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);

    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);

    // The traffic is collected: the App is checked
    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connFlagsFiltered(conn));
    ASSERT_FALSE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);

    // By the Zone
    conn = connFilterConn("1.1.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);
    ASSERT_EQ(conn.act.zone_id, 1);

    // Not listed
    conn = connFilterConn("8.8.4.4");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // Blocked address
    conn = connFilterConn("8.8.8.4");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_BLOCK_INET);

    // Blocked Internet
    confFlags()->block_inet_traffic = true;

    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
}

TEST_F(ConnFilterTest, fortService)
{
    // Without the Service its connections are filtered
    ASSERT_FALSE(confFlags()->dns_forwarder_enabled);

    confFlags()->dns_forwarder_enabled = true;
    setFilterMode(FirewallConf::ModeBlockAll);

    // Allowed
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_TRUE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER);

    // The traffic is collected: the App is checked
    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    // Blocked Internet
    confFlags()->block_inet_traffic = true;

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_UNKNOWN);

    confFlags()->block_inet_traffic = false;

    // Filtered
    confFlags()->dns_forwarder_enabled = false;

    conn = connFilterConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);
}

TEST_F(ConnFilterTest, fortServiceHttp3)
{
    writeConf({ .dnsHttp3Ips = { "2606:4700:4700::1111", "8.8.8.8" } });

    confFlags()->dns_forwarder_enabled = true;
    setFilterMode(FirewallConf::ModeBlockAll);

    // Allowed: the System's QUIC to the DNS Forwarder's HTTP/3 servers
    FORT_CONF_META_CONN conn = connFilterSystemConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER);

    conn = connFilterSystemConn("2606:4700:4700::1111");
    ASSERT_TRUE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER);

    // Filtered: not the servers' QUIC
    conn = connFilterSystemConn("8.8.4.4");
    ASSERT_FALSE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    conn = connFilterSystemConn("8.8.8.8", IpProto_TCP);
    ASSERT_FALSE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    conn = connFilterSystemConn("8.8.8.8", IpProto_UDP, 853);
    ASSERT_FALSE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    conn = connFilterSystemConn("8.8.8.8");
    conn.inbound = true;
    ASSERT_FALSE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // Filtered: not the System
    conn = connFilterSystemConn("8.8.8.8");
    conn.process_id = 1000;
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // Allowed: without the DNS Forwarder, the servers' tests
    confFlags()->dns_forwarder_enabled = false;

    conn = connFilterSystemConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("System", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_DNS_FORWARDER);
}

TEST_F(ConnFilterTest, dnsPorts)
{
    const auto dnsConn = [](const char *ip, UCHAR ipProto = IpProto_UDP, UINT16 port = 53) {
        FORT_CONF_META_CONN conn = connFilterConn(ip);
        conn.ip_proto = ipProto;
        conn.remote_port = port;
        return conn;
    };

    // Not blocked
    FORT_CONF_META_CONN conn = dnsConn("8.8.8.8");
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = dnsConn("8.8.8.8", IpProto_TCP, 853);
    ASSERT_FALSE(connFlagsFiltered(conn));

    confFlags()->block_dns_ports = true;

    // Not blocked: the DNS Forwarder is disabled
    conn = dnsConn("8.8.8.8");
    ASSERT_FALSE(connFlagsFiltered(conn));

    confFlags()->dns_forwarder_enabled = true;

    // Blocked
    conn = dnsConn("8.8.8.8");
    ASSERT_TRUE(connFlagsFiltered(conn));
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_DNS);

    conn = dnsConn("8.8.8.8", IpProto_TCP);
    ASSERT_TRUE(connFlagsFiltered(conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_DNS);

    // Blocked: DNS over TLS and over QUIC
    conn = dnsConn("8.8.8.8", IpProto_TCP, 853);
    ASSERT_TRUE(connFlagsFiltered(conn));
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_DOT);

    conn = dnsConn("8.8.8.8", IpProto_UDP, 853);
    ASSERT_TRUE(connFlagsFiltered(conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_DOT);

    // Before the Local Network allowed
    conn = dnsConn("192.168.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_DNS);

    // Not the DNS ports
    conn = dnsConn("8.8.8.8", IpProto_TCP, 443);
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = dnsConn("8.8.8.8", IpProto_ICMP);
    ASSERT_FALSE(connFlagsFiltered(conn));

    // Inbound
    conn = dnsConn("8.8.8.8");
    conn.inbound = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    // The DNS Forwarder asks the upstream servers
    conn = dnsConn("8.8.8.8");
    conn.is_fort_service = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    conn = dnsConn("8.8.8.8", IpProto_TCP, 853);
    conn.is_fort_service = true;
    ASSERT_FALSE(connFlagsFiltered(conn));

    // The DNS Forwarder is asked by the loopback
    confFlags()->filter_locals = true;

    conn = dnsConn("127.0.0.1");
    conn.is_loopback = true;
    connFlagsFiltered(conn);
    ASSERT_FALSE(conn.act.blocked);
    ASSERT_NE(conn.reason, FORT_CONN_REASON_BLOCK_DNS);
}

TEST_F(ConnFilterTest, filterModes)
{
    const auto checkMode = [&](FirewallConf::FilterMode mode, FORT_CONF_META_CONN &conn) {
        setFilterMode(mode);

        conn = connFilterConn("8.8.8.8");
        return connFilter("C:\\App\\unknown.exe", conn);
    };

    FORT_CONF_META_CONN conn;

    confFlags()->log_app = true; // the unknown App is asked only when it's logged

    ASSERT_EQ(checkMode(FirewallConf::ModeAutoLearn, conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    ASSERT_EQ(checkMode(FirewallConf::ModeAskToConnect, conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    ASSERT_EQ(checkMode(FirewallConf::ModeBlockAll, conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    ASSERT_EQ(checkMode(FirewallConf::ModeAllowAll, conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    ASSERT_EQ(checkMode(FirewallConf::ModeIgnore, conn), DriverCommon::ConnFilterIgnored);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // The reused conn's results are reset
    setFilterMode(FirewallConf::ModeBlockAll);

    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ignore);

    // The known App
    setFilterMode(FirewallConf::ModeIgnore);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\allowed.exe", conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, askToConnect)
{
    App alertedApp = wildcardApp("C:\\App\\alerted.exe", /*blocked=*/true);
    alertedApp.alerted = true;

    m_apps << alertedApp;
    writeConf();

    writeRules(TestRuleList({ { .ruleId = 1, .ruleText = "1.1.1.1" } }, /*globPreRuleId=*/1));

    setFilterMode(FirewallConf::ModeAskToConnect);

    // The not logged unknown App is blocked
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    confFlags()->log_app = true;

    // The unknown and alerted Apps are asked
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\alerted.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // The known App is not asked
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\allowed.exe", conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // Pre Apps: allow the unknown App without asking
    conn = connFilterConn("1.1.1.1");
    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_PRE);

    // The alerted App is filtered by its flags in other Filter Modes
    setFilterMode(FirewallConf::ModeAllowAll);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\alerted.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, appAsked)
{
    const struct
    {
        bool askToConnect;
        bool logApp;
        bool found;
        bool publisherMismatch = false;
        bool alerted;
        bool asked;
    } cases[] = {
        // Other Filter Modes
        { .askToConnect = false, .logApp = true, .found = false, .alerted = false, .asked = false },
        { .askToConnect = false, .logApp = true, .found = true, .alerted = true, .asked = false },
        // The unknown App only when it's logged
        { .askToConnect = true, .logApp = false, .found = false, .alerted = false, .asked = false },
        { .askToConnect = true, .logApp = true, .found = false, .alerted = false, .asked = true },
        // The Program's file mismatch, logged or not
        { .askToConnect = false, .publisherMismatch = true, .asked = false },
        { .askToConnect = true, .logApp = false, .publisherMismatch = true, .asked = true },
        { .askToConnect = true, .logApp = true, .publisherMismatch = true, .asked = true },
        // The known App only when it's alerted, logged or not
        { .askToConnect = true, .logApp = true, .found = true, .alerted = false, .asked = false },
        { .askToConnect = true, .logApp = false, .found = true, .alerted = true, .asked = true },
        { .askToConnect = true, .logApp = true, .found = true, .alerted = true, .asked = true },
    };

    int index = 0;
    for (const auto &c : cases) {
        FORT_CONF_FLAGS confFlags = {};
        confFlags.ask_to_connect = c.askToConnect;
        confFlags.log_app = c.logApp;

        FORT_APP_DATA appData = {};
        appData.flags.found = c.found;
        appData.flags.publisher_mismatch = c.publisherMismatch;
        appData.flags.alerted = c.alerted;

        ASSERT_EQ(DriverCommon::confAppAsked(confFlags, appData), c.asked) << "case: " << index;

        ++index;
    }
}

TEST_F(ConnFilterTest, askAction)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);
    askApp.filtersText = "IP(1.1.1.1):Act(Allow)\n;\n"
                         "IP(2.2.2.2):Act(Block)";

    App filtersApp = wildcardApp("C:\\App\\filters.exe");
    filtersApp.filtersText = "IP(1.1.1.1):Act(Ask)\n;\n"
                             "# Terminating\n;\n"
                             "Act(Ask)";

    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 1 };

    m_apps << askApp << filtersApp << ruleApp;
    writeConf();

    writeRules(
            TestRuleList({ { .blocked = true, .ask = true, .ruleId = 1, .ruleText = "3.3.3.3" } }));

    // In any Filter Mode
    setFilterMode(FirewallConf::ModeBlockAll);

    // The Program's not filtered connections are asked
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\ask.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = connFilterConn("1.1.1.1");
    ASSERT_EQ(connFilter("C:\\App\\ask.exe", conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    conn = connFilterConn("2.2.2.2");
    ASSERT_EQ(connFilter("C:\\App\\ask.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    // The filter's and Terminating Rule's Ask
    conn = connFilterConn("1.1.1.1");
    ASSERT_EQ(connFilter("C:\\App\\filters.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\filters.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    // The Rule's Ask
    conn = connFilterConn("3.3.3.3");
    ASSERT_EQ(connFilter("C:\\App\\rule.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\rule.exe", conn), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, askDecisions)
{
    App askApp = wildcardApp("C:\\App\\ask.exe");
    askApp.setAction(App::ActionAsk);
    askApp.zones.reject_mask = connFilterZone1;

    App alertedApp = wildcardApp("C:\\App\\alerted.exe", /*blocked=*/true);
    alertedApp.alerted = true;

    App groupApp = wildcardApp("C:\\App\\group.exe");
    groupApp.groups = 0b01u; // Group 1

    m_apps << askApp << alertedApp << groupApp;
    writeConf();

    writeZone1("9.0.0.0/8");

    writeRules(TestRuleList(
            { { .blocked = true, .ask = true, .ruleId = 1, .ruleText = "3.3.3.3" },
                    { .blocked = true, .ask = true, .ruleId = 2, .ruleText = "4.4.4.4" } },
            /*globPreRuleId=*/0, /*globPostRuleId=*/2));

    writeGroups({ { .groupId = 1, .ruleId = 1 } }, /*activeMask=*/0b01u);

    // The Global Rule Post Apps' Ask: the unknown App is asked only when it's logged
    setFilterMode(FirewallConf::ModeAllowAll);

    FORT_CONF_META_CONN conn = connFilterConn("4.4.4.4");
    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);

    confFlags()->log_app = true;

    conn = connFilterConn("4.4.4.4");
    ASSERT_EQ(connFilter("C:\\App\\unknown.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);

    // The Group's Rule's Ask
    conn = connFilterConn("3.3.3.3");
    ASSERT_EQ(connFilter("C:\\App\\group.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_FALSE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    // The Ask App's rejected Zone blocks without asking
    conn = connFilterConn("9.9.9.9");
    ASSERT_EQ(connFilter("C:\\App\\ask.exe", conn), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);

    // Ask to Connect: the alerted App is asked, logged or not
    setFilterMode(FirewallConf::ModeAskToConnect);
    confFlags()->log_app = false;

    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\alerted.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);

    // The Ask App is asked by its action
    conn = connFilterConn("8.8.8.8");
    ASSERT_EQ(connFilter("C:\\App\\ask.exe", conn), DriverCommon::ConnFilterAsk);
    ASSERT_TRUE(conn.app_asked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, appFlags)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.blocked = true;

    App inboundApp = wildcardApp("C:\\App\\inbound.exe");
    inboundApp.blockInbound = true;

    App outboundApp = wildcardApp("C:\\App\\outbound.exe");
    outboundApp.blockOutbound = true;

    App lanApp = wildcardApp("C:\\App\\lan.exe");
    lanApp.blockInet = true;

    App inetApp = wildcardApp("C:\\App\\inet.exe");
    inetApp.blockLan = true;

    m_apps << blockedApp << inboundApp << outboundApp << lanApp << inetApp;
    writeConf();

    confFlags()->filter_local_net = true;

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\blocked.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // Block Inbound
    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_FALSE(connAllowed("C:\\App\\inbound.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_INBOUND);

    conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\inbound.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // Block Outbound
    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\outbound.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_OUTBOUND);

    conn = connFilterConn("8.8.8.8", /*inbound=*/true);
    ASSERT_TRUE(connAllowed("C:\\App\\outbound.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // Block Internet
    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\lan.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_INET);

    conn = connFilterConn("192.168.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\lan.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // Block LAN, except the filtered loopback
    conn = connFilterConn("192.168.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\inet.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_BLOCK_LAN);

    conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\inet.exe", conn));

    confFlags()->filter_locals = true;

    conn = connFilterConn("127.0.0.1");
    conn.is_loopback = true;
    ASSERT_TRUE(connAllowed("C:\\App\\inet.exe", conn));
    ASSERT_TRUE(conn.is_local_net);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, groups)
{
    App groupApp = wildcardApp("C:\\App\\group.exe");
    groupApp.groups = 0b011u; // Groups 1 and 2

    m_apps << groupApp;
    writeConf();

    writeRules(TestRuleList({ { .blocked = true, .ruleId = 1, .ruleText = "1.1.1.1:80" } }));

    // The Group 1 is disabled, the Group 2 has the Rule
    writeGroups({ { .groupId = 1 }, { .groupId = 2, .ruleId = 1 } }, /*activeMask=*/0b010u);

    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\group.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\group.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    // All Groups are disabled
    writeGroups({ { .groupId = 1 }, { .groupId = 2, .ruleId = 1 } }, /*activeMask=*/0);

    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\group.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_GROUP);

    confFlags()->group_blocked = false;

    conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\group.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, appRule)
{
    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 2 };

    m_apps << ruleApp;
    writeConf();

    writeRules(TestRuleList({
            { .ruleId = 1, .ruleText = "1.1.1.1" },
            { .blocked = true, .ruleId = 2, .ruleText = "2.2.2.2" },
    }));

    FORT_CONF_META_CONN conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 2);

    // The Program's Rule is the top one, without sub-Rules
    ASSERT_EQ(conn.sub_rule_ids_count, 0);

    // The reused conn's Rule id is reset
    conn.remote_ip.v4 = NetFormatUtil::textToIp4("1.1.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_EQ(conn.rule_id, 0);
}

TEST_F(ConnFilterTest, terminatingRule)
{
    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 1 };

    m_apps << ruleApp;
    writeConf();

    // The Rule filters nothing, so it terminates
    writeRules(TestRuleList({ { .terminate = true, .ruleId = 1, .ruleText = "1.1.1.1" } }));

    FORT_CONF_META_CONN conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_FALSE(conn.act.drop_blocked);

    writeRules(TestRuleList(
            { { .terminate = true, .terminateDrop = true, .ruleId = 1, .ruleText = "1.1.1.1" } }));

    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_TRUE(conn.act.drop_blocked);

    writeRules(TestRuleList({ { .terminate = true,
            .terminateBlocked = false,
            .ruleId = 1,
            .ruleText = "1.1.1.1" } }));

    conn = connFilterConn("2.2.2.2");
    ASSERT_TRUE(connAllowed("C:\\App\\rule.exe", conn));
}

TEST_F(ConnFilterTest, rulePeriods)
{
    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 1 };

    App noPeriodApp = wildcardApp("C:\\App\\no-period.exe");
    noPeriodApp.ruleSet = { 2 };

    m_apps << ruleApp << noPeriodApp;

    writeRules(TestRuleList({
            { .blocked = true, .periodId = 2, .ruleId = 1, .ruleText = "2.2.2.2" },
            { .blocked = true,
                    .periodEnabled = false, // the Time Period isn't applied
                    .periodId = 2,
                    .ruleId = 2,
                    .ruleText = "2.2.2.2" },
    }));

    // The Rules' Time Period is inactive
    writeConf({ .activePeriodsMask = 0b01 });

    FORT_CONF_META_CONN conn = connFilterConn("2.2.2.2");
    ASSERT_TRUE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
    ASSERT_EQ(conn.rule_id, 0);

    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\no-period.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 2);

    // The Rules' Time Period is active
    writeConf({ .activePeriodsMask = 0b10 });

    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);
}

TEST_F(ConnFilterTest, globalRules)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.blocked = true;

    m_apps << blockedApp;
    writeConf();

    writeRules(TestRuleList(
            {
                    { .ruleId = 1, .ruleText = "1.1.1.1" },
                    { .blocked = true, .ruleId = 2, .ruleText = "2.2.2.2" },
            },
            /*globPreRuleId=*/1, /*globPostRuleId=*/2));

    // Pre Apps: allow the blocked App
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\blocked.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_PRE);
    ASSERT_EQ(conn.rule_id, 1);

    // Post Apps: block the allowed App
    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);
    ASSERT_EQ(conn.rule_id, 2);

    // Post Apps: not checked for the unknown App, blocked by the Filter Mode
    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);
    ASSERT_EQ(conn.rule_id, 0);

    // Post Apps: checked for the unknown App, allowed by the Filter Mode
    setFilterMode(FirewallConf::ModeAllowAll);

    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);
}

TEST_F(ConnFilterTest, appFilters)
{
    App filtersApp = wildcardApp("C:\\App\\filters.exe");
    filtersApp.filtersText = "IP(1.1.1.1):Act(Block)\n;\n"
                             "IP(2.2.2.2):Act(Allow)\n;\n"
                             "# Terminating\n;\n"
                             "Act(Drop):Opt(Alert)";

    App prefixApp = wildcardApp("C:\\Prefix\\**");
    prefixApp.filtersText = "IP(1.1.1.1):Act(Block)";

    App ruleApp = wildcardApp("C:\\App\\rule.exe");
    ruleApp.ruleSet = { 1 };
    ruleApp.filtersText = "IP(1.1.1.1):Act(Block)";

    m_apps << filtersApp << prefixApp << ruleApp;
    writeConf();

    writeRules(TestRuleList({ { .ruleId = 1, .ruleText = "1.1.1.1" } }));

    // Filters
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\filters.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);
    ASSERT_FALSE(conn.act.drop_blocked);

    conn = connFilterConn("2.2.2.2");
    ASSERT_TRUE(connAllowed("C:\\App\\filters.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    // Terminating Rule
    conn = connFilterConn("3.3.3.3");
    ASSERT_FALSE(connAllowed("C:\\App\\filters.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);
    ASSERT_TRUE(conn.act.drop_blocked);
    ASSERT_TRUE(conn.act.conn_alert);

    // Prefix app's filters, without the Terminating Rule
    conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\Prefix\\app.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);

    conn = connFilterConn("3.3.3.3");
    ASSERT_TRUE(connAllowed("C:\\Prefix\\app.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);

    // The Program's filters are checked before its Rules
    conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\rule.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);
    ASSERT_EQ(conn.rule_id, 0);
}

TEST_F(ConnFilterTest, appRules)
{
    App rulesApp = wildcardApp("C:\\App\\rules.exe");
    rulesApp.ruleSet = { 2, 1 };
    rulesApp.filtersText = "IP(3.3.3.3):Act(Allow)\n;\n"
                           "# Terminating\n;\n"
                           "Act(Block)";

    m_apps << rulesApp;
    writeConf();

    writeRules(TestRuleList({
            { .ruleId = 1, .ruleText = "1.1.1.1\n4.4.4.4" },
            { .blocked = true, .ruleId = 2, .ruleText = "1.1.1.1\n3.3.3.3" },
    }));

    // The Rules in their order
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\rules.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 2);

    conn = connFilterConn("4.4.4.4");
    ASSERT_TRUE(connAllowed("C:\\App\\rules.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    // The filters before the Rules
    conn = connFilterConn("3.3.3.3");
    ASSERT_TRUE(connAllowed("C:\\App\\rules.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);
    ASSERT_EQ(conn.rule_id, 0);

    // The Terminating Rule after the Rules
    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\rules.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM_FILTER);
    ASSERT_EQ(conn.rule_id, 0);
}

TEST_F(ConnFilterTest, appZones)
{
    App acceptApp = wildcardApp("C:\\App\\accept.exe");
    acceptApp.zones.accept_mask = connFilterZone1;

    App rejectApp = wildcardApp("C:\\App\\reject.exe");
    rejectApp.zones.reject_mask = connFilterZone1;

    m_apps << acceptApp << rejectApp;
    writeConf();

    writeZone1("8.0.0.0/8");

    // Accepted Zones
    FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
    ASSERT_TRUE(connAllowed("C:\\App\\accept.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);
    ASSERT_EQ(conn.act.zone_id, 1);

    conn = connFilterConn("9.9.9.9");
    ASSERT_FALSE(connAllowed("C:\\App\\accept.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);

    // Rejected Zones
    conn = connFilterConn("8.8.8.8");
    ASSERT_FALSE(connAllowed("C:\\App\\reject.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);
    ASSERT_EQ(conn.act.zone_id, 1);

    conn = connFilterConn("9.9.9.9");
    ASSERT_TRUE(connAllowed("C:\\App\\reject.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

TEST_F(ConnFilterTest, appHostZones)
{
    App acceptApp = wildcardApp("C:\\App\\accept.exe");
    acceptApp.zones.accept_mask = connFilterZone1;

    m_apps << acceptApp;
    writeConf();

    writeZone1(""); // the Hosts Zone's addresses are added at runtime

    // The Zone's IP
    FORT_CONF_META_CONN conn = connFilterConn("9.9.9.9");
    conn.host_zones_mask = connFilterZone1;
    ASSERT_TRUE(connAllowed("C:\\App\\accept.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);
    ASSERT_EQ(conn.act.zone_id, 1);

    // Not added
    conn = connFilterConn("9.9.9.9");
    ASSERT_FALSE(connAllowed("C:\\App\\accept.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);

    // Another Zone's IP
    conn = connFilterConn("9.9.9.9");
    conn.host_zones_mask = (connFilterZone1 << 1);
    ASSERT_FALSE(connAllowed("C:\\App\\accept.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_ZONE);
}

TEST_F(ConnFilterTest, appHostNames)
{
    App rulesApp = wildcardApp("C:\\App\\rules.exe");
    rulesApp.ruleSet = { 1 };

    m_apps << rulesApp;
    writeConf();

    writeRules(TestRuleList({
            { .blocked = true, .ruleId = 1, .ruleText = "host(example.com)" },
    }));

    // The name's IP
    const QVector<quint64> nameIds = { HostRange::nameId(u"example.com") };

    FORT_CONF_META_CONN conn = connFilterConn("9.9.9.9");
    ASSERT_FALSE(connAllowed("C:\\App\\rules.exe", conn, &nameIds));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE);
    ASSERT_EQ(conn.rule_id, 1);

    // Another name's IP
    const QVector<quint64> otherNameIds = { HostRange::nameId(u"example.net") };

    conn = connFilterConn("9.9.9.9");
    ASSERT_TRUE(connAllowed("C:\\App\\rules.exe", conn, &otherNameIds));
    ASSERT_EQ(conn.rule_id, 0);

    // No names' addresses
    conn = connFilterConn("9.9.9.9");
    ASSERT_TRUE(connAllowed("C:\\App\\rules.exe", conn));
    ASSERT_EQ(conn.rule_id, 0);
}

TEST_F(ConnFilterTest, hostDependent)
{
    App rulesApp = wildcardApp("C:\\App\\rules.exe");
    rulesApp.ruleSet = { 1 };

    App acceptApp = wildcardApp("C:\\App\\accept.exe");
    acceptApp.zones.accept_mask = connFilterZone1;

    m_apps << rulesApp << acceptApp;
    writeConf();

    writeRules(TestRuleList({
            { .blocked = true, .ruleId = 1, .ruleText = "host(example.com)" },
    }));

    writeZone1(""); // the Hosts Zone's addresses are added at runtime

    // A host() filter decides by the names
    const HostMatch namesMatch = { .nameIds = { HostRange::nameId(u"example.com") } };

    ASSERT_TRUE(connHostDependent("C:\\App\\rules.exe", namesMatch));
    ASSERT_FALSE(connHostDependent("C:\\App\\allowed.exe", namesMatch));

    // A Hosts Zone decides by the names
    const HostMatch zonesMatch = { .zonesMask = connFilterZone1 };

    ASSERT_TRUE(connHostDependent("C:\\App\\accept.exe", zonesMatch));
    ASSERT_FALSE(connHostDependent("C:\\App\\rules.exe", zonesMatch));

    // No names
    ASSERT_FALSE(connHostDependent("C:\\App\\rules.exe", {}));
}
