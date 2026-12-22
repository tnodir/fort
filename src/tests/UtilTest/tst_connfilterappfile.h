#pragma once

#include "tst_connfilter.h"

class ConnFilterAppFileTest : public ConnFilterTest
{
protected:
    void checkAppMismatch(const App &app, const FORT_APP_FILE &mismatchFile,
            const FORT_APP_FILE &matchFile, FortConnReason reason);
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

TEST_F(ConnFilterAppFileTest, appPublisherMismatch)
{
    App signedApp;
    signedApp.publisherId = 1;
    signedApp.appPath = "C:\\App\\signed.exe";

    checkAppMismatch(signedApp, { .publisher_id = 2 }, { .publisher_id = 1 },
            FORT_CONN_REASON_APP_PUBLISHER_MISMATCH);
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
