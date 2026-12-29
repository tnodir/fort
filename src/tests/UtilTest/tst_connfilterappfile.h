#pragma once

#include "tst_connfilter.h"

class ConnFilterAppFileTest : public ConnFilterTest
{
protected:
    void checkAppMismatch(const App &app, const FORT_APP_FILE &mismatchFile,
            const FORT_APP_FILE &matchFile, FortConnReason reason);
    void writeAllProxiedConf();
};

void ConnFilterAppFileTest::checkAppMismatch(const App &app, const FORT_APP_FILE &mismatchFile,
        const FORT_APP_FILE &matchFile, FortConnReason reason)
{
    m_apps << app;
    writeConf();

    ASSERT_TRUE(PCFORT_CONF(m_confBuf.data() + DriverCommon::confIoConfOff())->file_checks);

    const auto checkMode = [&](FirewallConf::FilterMode mode, FORT_CONF_META_CONN &conn,
                                   const FORT_APP_FILE &file) {
        setFilterMode(mode);

        conn = connFilterConn("8.8.8.8");
        return DriverCommon::confConnFilter(
                connFilterConf(), &conn, confAppFind(app.appPath, file));
    };

    FORT_CONF_META_CONN conn;

    // Asked in the Ask to Connect mode, the new Programs logged or not
    for (const bool logApp : { false, true }) {
        confFlags()->log_app = logApp;

        ASSERT_EQ(checkMode(FirewallConf::ModeAskToConnect, conn, mismatchFile),
                DriverCommon::ConnFilterAsk);
        ASSERT_TRUE(conn.app_asked);
        ASSERT_EQ(conn.reason, reason);
    }

    // Blocked in the other Filter Modes
    for (const auto mode : { FirewallConf::ModeAutoLearn, FirewallConf::ModeBlockAll,
                 FirewallConf::ModeAllowAll, FirewallConf::ModeIgnore }) {
        ASSERT_EQ(checkMode(mode, conn, mismatchFile), DriverCommon::ConnFilterBlocked);
        ASSERT_FALSE(conn.ignore);
        ASSERT_EQ(conn.reason, reason);
    }

    // The Program's file
    ASSERT_EQ(checkMode(FirewallConf::ModeAskToConnect, conn, matchFile),
            DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROGRAM);
}

// The publisher's masks with the proxies 2, Default and "No Proxy", the Default Proxy 1 for all
// programs
void ConnFilterAppFileTest::writeAllProxiedConf()
{
    App proxiedApp;
    proxiedApp.isWildcard = true;
    proxiedApp.publisherId = 1;
    proxiedApp.proxyId = 2;
    proxiedApp.appOriginPath = proxiedApp.appPath = "C:\\Proxied\\**";

    App defaultApp = proxiedApp;
    defaultApp.proxyId = App::ProxyIdUnset;
    defaultApp.appOriginPath = defaultApp.appPath = "C:\\Default\\**";

    App noProxyApp = proxiedApp;
    noProxyApp.proxyId = App::ProxyIdNone;
    noProxyApp.appOriginPath = noProxyApp.appPath = "C:\\NoProxy\\**";

    m_apps << proxiedApp << defaultApp << noProxyApp;
    m_trustedPublisherIds = { 4 };
    m_conf.inetAddressGroup()->setIncludeText("8.8.8.0/24");
    m_conf.setDefaultProxy({ .allPrograms = true, .proxyId = 1 });
    writeConf();

    confFlags()->proxy_enabled = true;
}

TEST_F(ConnFilterAppFileTest, appPublisherMismatch)
{
    App signedApp;
    signedApp.publisherId = 1;
    signedApp.appPath = "C:\\App\\signed.exe";

    checkAppMismatch(signedApp, { .publisher_id = 2 }, { .publisher_id = 1 },
            FORT_CONN_REASON_APP_PUBLISHER_MISMATCH);
}

TEST_F(ConnFilterAppFileTest, maskPublisherMismatch)
{
    App maskApp = publisherApp(1, "C:\\App\\**\n");
    maskApp.appPath = "C:\\App\\signed.exe"; // to find by

    checkAppMismatch(maskApp, { .publisher_id = 2 }, { .publisher_id = 1 },
            FORT_CONN_REASON_APP_PUBLISHER_MISMATCH);
    checkAppMismatch(maskApp, { .unverified = true }, { .publisher_id = 1 },
            FORT_CONN_REASON_APP_FILE_UNVERIFIED);
}

TEST_F(ConnFilterAppFileTest, appFileChanged)
{
    App snapshotApp;
    snapshotApp.appPath = "C:\\App\\app.exe";
    snapshotApp.fileSnapshot.version = "1.0";

    checkAppMismatch(snapshotApp, { .changed = true }, { .changed = false },
            FORT_CONN_REASON_APP_FILE_CHANGED);
}

TEST_F(ConnFilterAppFileTest, appFileUnverified)
{
    App signedApp;
    signedApp.publisherId = 1;
    signedApp.appPath = "C:\\App\\signed.exe";

    checkAppMismatch(signedApp, { .unverified = true }, { .publisher_id = 1 },
            FORT_CONN_REASON_APP_FILE_UNVERIFIED);
}

// The asked Program is allowed, while its publisher is trusted
TEST_F(ConnFilterAppFileTest, trustedPublisherApp)
{
    App app;
    app.trustPublisher = true;
    app.setAction(App::ActionAsk);
    app.publisherId = 1;
    app.appPath = "C:\\App\\trusted.exe";

    App userApp = app; // asked by the user
    userApp.trustPublisher = false;
    userApp.appPath = "C:\\App\\user.exe";

    m_apps << app << userApp;

    const auto checkApp = [&](const App &app, const FORT_APP_FILE &file) {
        FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");

        return DriverCommon::confConnFilter(
                connFilterConf(), &conn, confAppFind(app.appPath, file));
    };

    for (const bool trusted : { false, true }) {
        m_trustedPublisherIds = trusted ? QList<quint16> { 1 } : QList<quint16>();
        writeConf();

        const auto expected =
                trusted ? DriverCommon::ConnFilterAllowed : DriverCommon::ConnFilterAsk;

        for (const auto mode : { FirewallConf::ModeAskToConnect, FirewallConf::ModeBlockAll,
                     FirewallConf::ModeAllowAll }) {
            setFilterMode(mode);

            ASSERT_EQ(checkApp(app, { .publisher_id = 1 }), expected);
            ASSERT_EQ(checkApp(userApp, { .publisher_id = 1 }), DriverCommon::ConnFilterAsk);
        }

        // Another publisher's file isn't allowed by the trust
        ASSERT_EQ(checkApp(app, { .publisher_id = 2 }), DriverCommon::ConnFilterBlocked);
    }

    // The publisher's narrower mask doesn't change the trust, nor is it a trust
    App maskApp = publisherApp(1, "C:\\App\\**\n", /*blocked=*/true);
    maskApp.appId = 1;

    m_apps << maskApp;
    writeConf();
    ASSERT_EQ(checkApp(app, { .publisher_id = 1 }), DriverCommon::ConnFilterAllowed);

    m_trustedPublisherIds.clear();
    writeConf();
    ASSERT_EQ(checkApp(app, { .publisher_id = 1 }), DriverCommon::ConnFilterAsk);
}

// The mask's own action for its publisher's files: the trust changes the Ask one only
TEST_F(ConnFilterAppFileTest, trustedPublisherMask)
{
    const FORT_APP_FILE file = { .publisher_id = 1 };
    const FORT_APP_FILE untrustedFile = { .untrusted = 1, .publisher_id = 1 };

    // The mask of all the files has the same path as the trusted publisher's entry
    for (const char *mask : { "C:\\App\\**\n", "**\n" }) {
        const auto checkMask = [&](App::Action action, bool trustPublisher, bool trusted,
                                       const FORT_APP_FILE &appFile) {
            App maskApp = publisherApp(1, mask);
            maskApp.trustPublisher = trustPublisher;
            maskApp.setAction(action);

            m_apps = { maskApp };
            m_trustedPublisherIds = trusted ? QList<quint16> { 1 } : QList<quint16>();
            writeConf();
            setFilterMode(FirewallConf::ModeBlockAll);

            FORT_CONF_META_CONN conn = connFilterConn("8.8.8.8");
            return DriverCommon::confConnFilter(
                    connFilterConf(), &conn, confAppFind("C:\\App\\app.exe", appFile));
        };

        for (const bool trustPublisher : { false, true }) {
            for (const bool trusted : { false, true }) {
                ASSERT_EQ(checkMask(App::ActionAllow, trustPublisher, trusted, file),
                        DriverCommon::ConnFilterAllowed);
                ASSERT_EQ(checkMask(App::ActionBlock, trustPublisher, trusted, file),
                        DriverCommon::ConnFilterBlocked);
                ASSERT_EQ(checkMask(App::ActionAsk, trustPublisher, trusted, file),
                        trustPublisher && trusted ? DriverCommon::ConnFilterAllowed
                                                  : DriverCommon::ConnFilterAsk);

                // The file isn't covered by the trusted publishers
                ASSERT_EQ(checkMask(App::ActionAllow, trustPublisher, trusted, untrustedFile),
                        DriverCommon::ConnFilterAllowed);
                ASSERT_EQ(checkMask(App::ActionAsk, trustPublisher, trusted, untrustedFile),
                        DriverCommon::ConnFilterAsk);
            }
        }
    }
}

TEST_F(ConnFilterAppFileTest, appFileNeeded)
{
    App signedApp;
    signedApp.publisherId = 1;
    signedApp.appPath = "C:\\App\\signed.exe";

    App snapshotApp;
    snapshotApp.appPath = "C:\\App\\snapshot.exe";
    snapshotApp.fileSnapshot.version = "1.0";

    App pathApp;
    pathApp.appPath = "C:\\App\\path.exe";

    m_apps << signedApp << snapshotApp << pathApp;
    writeConf();

    const char *drvConf = m_confBuf.data() + DriverCommon::confIoConfOff();

    const auto isFileNeeded = [&](const QString &appPath, bool inherited = false) {
        auto app = DriverCommon::confAppFind(drvConf, appPath);
        return DriverCommon::confAppFileNeeded(drvConf, app.data, inherited);
    };

    ASSERT_TRUE(isFileNeeded(signedApp.appPath));
    ASSERT_TRUE(isFileNeeded(snapshotApp.appPath));
    ASSERT_FALSE(isFileNeeded(pathApp.appPath));

    // The inherited name's publisher is checked, not its snapshot
    ASSERT_TRUE(isFileNeeded(signedApp.appPath, /*inherited=*/true));
    ASSERT_FALSE(isFileNeeded(snapshotApp.appPath, /*inherited=*/true));

    // The Program by the process's file of its publisher
    const auto app = DriverCommon::confAppFind(drvConf, signedApp.appPath);
    const auto fileApp =
            DriverCommon::confAppFileFind(drvConf, signedApp.appPath, app, { .publisher_id = 1 });

    ASSERT_TRUE(fileApp.data.flags.found);
    ASSERT_EQ(fileApp.data.app_id, app.data.app_id);
}

TEST_F(ConnFilterAppFileTest, appFileUnknown)
{
    App signedApp;
    signedApp.publisherId = 1;
    signedApp.appPath = "C:\\App\\signed.exe";

    m_apps << signedApp;
    writeConf();

    confFlags()->log_app = true;

    FORT_CONF_META_CONN conn;

    const auto checkConn = [&](const QString &appPath, bool fileUnknown) {
        conn = connFilterConn("8.8.8.8");
        conn.file_unknown = fileUnknown;

        return DriverCommon::confConnFilter(
                connFilterConf(), &conn, confAppFind(appPath, { .publisher_id = 1 }));
    };

    const QString unknownAppPath = "C:\\App\\unknown.exe";

    for (const auto mode : { FirewallConf::ModeAskToConnect, FirewallConf::ModeAllowAll }) {
        setFilterMode(mode);

        // Blocked till the process's file is checked
        ASSERT_EQ(checkConn(signedApp.appPath, /*fileUnknown=*/true),
                DriverCommon::ConnFilterBlocked);
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

        // The Program by the process's checked file
        ASSERT_EQ(checkConn(signedApp.appPath, /*fileUnknown=*/false),
                DriverCommon::ConnFilterAllowed);
    }

    // The unknown App is blocked till the process's file is checked
    ASSERT_EQ(checkConn(unknownAppPath, /*fileUnknown=*/true), DriverCommon::ConnFilterBlocked);
    ASSERT_FALSE(conn.ask_to_connect);

    // The unknown App is asked at once, while the process's file is checked
    setFilterMode(FirewallConf::ModeAskToConnect);

    ASSERT_EQ(checkConn(unknownAppPath, /*fileUnknown=*/true), DriverCommon::ConnFilterAsk);
    ASSERT_NE(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_TRUE(conn.app_asked);

    // Allowed by the flags (Filter Disabled, its traffic collected): not waiting for the file
    confFlags()->filter_enabled = false;
    confFlags()->log_stat = true;
    confFlags()->log_stat_no_filter = true;

    ASSERT_EQ(checkConn(signedApp.appPath, /*fileUnknown=*/true), DriverCommon::ConnFilterAllowed);
    ASSERT_NE(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);
}

// The connection allowed by the flags waits for the process's file, which may give it a proxy
TEST_F(ConnFilterAppFileTest, appFileUnknownProxied)
{
    App proxiedApp;
    proxiedApp.isWildcard = true;
    proxiedApp.publisherId = 1;
    proxiedApp.proxyId = 2;
    proxiedApp.appOriginPath = proxiedApp.appPath = "C:\\Proxied\\**";

    App signedApp = proxiedApp;
    signedApp.proxyId = 0;
    signedApp.appOriginPath = signedApp.appPath = "C:\\Direct\\**";

    m_apps << proxiedApp << signedApp;
    m_conf.inetAddressGroup()->setIncludeText("8.8.8.0/24");
    writeConf();

    confFlags()->proxy_enabled = true;
    drvConf()->proxies.locals_mask = (1u << 1);

    FORT_CONF_META_CONN conn;

    const auto checkConn = [&](const QString &appPath, const char *remoteIp) {
        conn = connFilterConn(remoteIp);
        conn.file_unknown = true;

        return connFilterProc(appPath, appPath, conn, /*hostNameIds=*/nullptr);
    };

    const QString proxiedPath = "C:\\Proxied\\app.exe";
    const QString directPath = "C:\\Direct\\app.exe";
    const char *lanIp = "192.168.1.1";

    // The allowed address
    ASSERT_EQ(checkConn(proxiedPath, "8.8.8.8"), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

    ASSERT_EQ(checkConn(directPath, "8.8.8.8"), DriverCommon::ConnFilterAllowed);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);

    // The LAN is allowed by the flags
    confFlags()->filter_local_net = false;

    ASSERT_EQ(checkConn(proxiedPath, lanIp), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

    ASSERT_EQ(checkConn(directPath, lanIp), DriverCommon::ConnFilterAllowed);

    // The proxies don't take the LAN
    drvConf()->proxies.locals_mask = 0;

    ASSERT_EQ(checkConn(proxiedPath, lanIp), DriverCommon::ConnFilterAllowed);

    // The proxies disabled
    drvConf()->proxies.locals_mask = (1u << 1);
    confFlags()->proxy_enabled = false;

    ASSERT_EQ(checkConn(proxiedPath, lanIp), DriverCommon::ConnFilterAllowed);

    // Decided by the known file
    confFlags()->proxy_enabled = true;

    conn = connFilterConn(lanIp);
    conn.file_unknown = false;

    ASSERT_EQ(DriverCommon::confConnFilter(
                      connFilterConf(), &conn, confAppFind(proxiedPath, { .publisher_id = 1 })),
            DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
}

// The unknown program goes by the Default Proxy for all programs: only another proxy is waited for
TEST_F(ConnFilterAppFileTest, appFileUnknownAllProxied)
{
    writeAllProxiedConf();

    FORT_CONF_META_CONN conn;

    const auto checkConn = [&](const QString &appPath, const char *remoteIp, quint8 proxyId) {
        conn = connFilterConn(remoteIp);
        conn.file_unknown = true;
        conn.proxied = (proxyId != 0);
        conn.proxy_id = proxyId;

        return connFilterProc(appPath, appPath, conn, /*hostNameIds=*/nullptr);
    };

    const char *proxiedPath = "C:\\Proxied\\app.exe";
    const char *noProxyPath = "C:\\NoProxy\\app.exe";
    const char *lanIp = "192.168.1.1";

    // The allowed address, by the default proxy already
    for (const char *path : { proxiedPath, noProxyPath }) {
        SCOPED_TRACE(path);
        ASSERT_EQ(checkConn(path, "8.8.8.8", /*proxyId=*/1), DriverCommon::ConnFilterBlocked);
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);
    }

    for (const char *path : { "C:\\Default\\app.exe", "D:\\any.exe" }) {
        SCOPED_TRACE(path);
        ASSERT_EQ(checkConn(path, "8.8.8.8", /*proxyId=*/1), DriverCommon::ConnFilterAllowed);
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_IP_ALLOW_INET);
    }

    // The LAN is allowed by the flags, only the mask's proxy takes it
    confFlags()->filter_local_net = false;
    drvConf()->proxies.locals_mask = (1u << 1);

    ASSERT_EQ(checkConn(proxiedPath, lanIp, /*proxyId=*/0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

    for (const char *path : { noProxyPath, "C:\\Default\\app.exe", "D:\\any.exe" }) {
        SCOPED_TRACE(path);
        ASSERT_EQ(checkConn(path, lanIp, /*proxyId=*/0), DriverCommon::ConnFilterAllowed);
    }

    // The default proxy takes the LAN, but not the connection
    drvConf()->proxies.locals_mask = (1u << 0);

    ASSERT_EQ(checkConn(noProxyPath, lanIp, /*proxyId=*/0), DriverCommon::ConnFilterBlocked);
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

    for (const char *path : { "C:\\Default\\app.exe", "D:\\any.exe" }) {
        SCOPED_TRACE(path);
        ASSERT_EQ(checkConn(path, lanIp, /*proxyId=*/0), DriverCommon::ConnFilterBlocked);
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    }
}

// The connection, which the relay drops, is blocked at once: it doesn't wait for the file
TEST_F(ConnFilterAppFileTest, appFileUnknownRedirectLost)
{
    writeAllProxiedConf();

    drvConf()->proxies.locals_mask = 0x03;

    const auto checkConn = [&](const char *appPath, const char *remoteIp) {
        FORT_CONF_META_CONN conn = connFilterConn(remoteIp);
        conn.ip_proto = IpProto_UDP;
        conn.file_unknown = true;
        conn.redirect_lost = true;
        conn.proxy_id = 1;

        ASSERT_EQ(connFilterProc(appPath, appPath, conn), DriverCommon::ConnFilterBlocked);
        ASSERT_FALSE(conn.ask_to_connect);
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_REDIRECT_LOST);
        ASSERT_EQ(conn.proxy_id, 1); // of its origin
    };

    // The LAN is decided by the Program, then allowed by the flags
    for (const bool filterLocalNet : { true, false }) {
        confFlags()->filter_local_net = filterLocalNet;

        for (const auto mode : { FirewallConf::ModeAskToConnect, FirewallConf::ModeBlockAll,
                     FirewallConf::ModeAllowAll }) {
            setFilterMode(mode);

            for (const char *path : { "C:\\Proxied\\app.exe", "D:\\any.exe" }) {
                SCOPED_TRACE(testing::Message()
                        << path << " mode=" << int(mode) << " filterLocalNet=" << filterLocalNet);
                ASSERT_NO_FATAL_FAILURE(checkConn(path, "1.1.1.1"));
                ASSERT_NO_FATAL_FAILURE(checkConn(path, "192.168.1.1"));
            }
        }
    }
}

// The UDP socket keeps its first proxy: not redirected, while the file may change its proxy
TEST_F(ConnFilterAppFileTest, appFileUnknownRedirected)
{
    writeAllProxiedConf();

    drvConf()->proxies.relay_ports.tcp_port4 = 1080;
    drvConf()->proxies.relay_ports.udp_port4 = 1081;
    drvConf()->proxies.udp_mask = (1u << 0) | (1u << 1);

    const auto isRedirected = [&](const QString &appPath, UCHAR ipProto, bool fileUnknown = true) {
        FORT_CONF_META_CONN conn = connFilterConn("9.9.9.9");
        conn.ip_proto = ipProto;
        conn.file_unknown = fileUnknown;

        const DriverCommon::ConnPaths paths(conn, appPath, appPath);
        const FORT_APP_FILE file = { .publisher_id = UINT16(fileUnknown ? 0 : 1) };

        return DriverCommon::confConnRedirected(
                connFilterConf(), &conn, confAppFind(appPath, file).data);
    };

    const char *proxiedPath = "C:\\Proxied\\app.exe";
    const char *noProxyPath = "C:\\NoProxy\\app.exe";

    for (const char *path : { proxiedPath, noProxyPath }) {
        SCOPED_TRACE(path);
        ASSERT_FALSE(isRedirected(path, IpProto_UDP));
        ASSERT_TRUE(isRedirected(path, IpProto_TCP));
    }

    for (const char *path : { "C:\\Default\\app.exe", "D:\\any.exe" }) {
        SCOPED_TRACE(path);
        ASSERT_TRUE(isRedirected(path, IpProto_UDP));
    }

    // By the known file
    ASSERT_TRUE(isRedirected(proxiedPath, IpProto_UDP, /*fileUnknown=*/false));
    ASSERT_FALSE(isRedirected(noProxyPath, IpProto_UDP, /*fileUnknown=*/false));

    // Nothing waits for the file, while the filter is off
    confFlags()->filter_enabled = false;

    ASSERT_TRUE(isRedirected(proxiedPath, IpProto_UDP));
}

// The not redirected LAN connection, which the Program's proxy takes, waits for the file
TEST_F(ConnFilterAppFileTest, appFileUnknownLanProxied)
{
    App proxiedApp;
    proxiedApp.isWildcard = true;
    proxiedApp.proxyId = 2;
    proxiedApp.appOriginPath = proxiedApp.appPath = "C:\\Unsigned\\**";

    m_apps << proxiedApp; // its file's changes are checked
    writeAllProxiedConf();

    confFlags()->filter_local_net = false;

    FORT_CONF_PROXIES &proxies = drvConf()->proxies;
    proxies.locals_mask = (1u << 0) | (1u << 1);
    proxies.relay_ports.tcp_port4 = 1080;
    proxies.relay_ports.udp_port4 = 1081;
    proxies.udp_mask = (1u << 0) | (1u << 1);

    FORT_CONF_META_CONN conn;

    const auto checkConn = [&](const QString &appPath, UCHAR ipProto, bool fileUnknown = true) {
        conn = connFilterConn("192.168.1.1");
        conn.ip_proto = ipProto;
        conn.file_unknown = fileUnknown;

        const auto result = connFilterProc(appPath, appPath, conn, /*hostNameIds=*/nullptr);
        ASSERT_EQ(result, DriverCommon::ConnFilterBlocked);
    };

    const char *paths[] = { "C:\\Unsigned\\app.exe", "C:\\Default\\app.exe", "D:\\any.exe" };

    for (const char *path : paths) {
        SCOPED_TRACE(path);

        ASSERT_NO_FATAL_FAILURE(checkConn(path, IpProto_UDP));
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PUBLISHER_PENDING);

        // Not redirected with the known file
        ASSERT_NO_FATAL_FAILURE(checkConn(path, IpProto_UDP, /*fileUnknown=*/false));
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);

        // Not redirected by any file
        ASSERT_NO_FATAL_FAILURE(checkConn(path, IpProto_ICMP));
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    }

    // The proxies don't take the UDP
    proxies.udp_mask = 0;

    for (const char *path : paths) {
        SCOPED_TRACE(path);
        ASSERT_NO_FATAL_FAILURE(checkConn(path, IpProto_UDP));
        ASSERT_EQ(conn.reason, FORT_CONN_REASON_PROXY_BLOCKED);
    }

    // The proxies skip the LAN
    proxies.locals_mask = 0;

    conn = connFilterConn("192.168.1.1");
    conn.file_unknown = true;
    ASSERT_EQ(connFilterProc(paths[0], paths[0], conn), DriverCommon::ConnFilterAllowed);
}
