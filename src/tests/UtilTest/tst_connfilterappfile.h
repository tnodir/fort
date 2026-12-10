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
