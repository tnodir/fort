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
