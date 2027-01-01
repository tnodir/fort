#pragma once

#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <numeric>

#include <googletest.h>
#include <inifilesettings.h>

#include <common/fortconf_valid.h>

#include <conf/addressgroup.h>
#include <conf/app.h>
#include <conf/confrulemanager.h>
#include <conf/firewallconf.h>
#include <conf/group.h>
#include <conf/presetrulesmanager.h>
#include <conf/rule.h>
#include <conf/speedlimit.h>
#include <driver/drivercommon.h>
#include <fortsettings.h>
#include <log/logentryconn.h>
#include <manager/envmanager.h>
#include <util/conf/confappswalker.h>
#include <util/conf/confbuffer.h>
#include <util/conf/confgroupswalker.h>
#include <util/conf/confruleswalker.h>
#include <util/conf/confspeedlimitswalker.h>
#include <util/conf/confutil.h>
#include <util/conf/hostrefs.h>
#include <util/fileutil.h>
#include <util/net/hostmatcher.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/stringutil.h>

#include <mocks/mocksqlitestmt.h>

#include "testconfwalkers.h"

class ConfUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void writeAppFileConf(ConfBuffer &confBuf);
};

void ConfUtilTest::SetUp() { }

void ConfUtilTest::TearDown() { }

TEST_F(ConfUtilTest, confWriteRead)
{
    EnvManager envManager;
    FirewallConf conf;

    AddressGroup *lanGroup = conf.lanAddressGroup();

    lanGroup->setIncludeAll(true);
    lanGroup->setExcludeAll(false);

    lanGroup->setIncludeText(QString());
    lanGroup->setExcludeText(NetUtil::localIpNetworksText());

    conf.setAppBlockAll(true);
    conf.setAppAllowAll(false);

    const TestApps testApps({
            wildcardApp("System", /*blocked=*/true),
            wildcardApp("C:\\Program Files\\Skype\\Phone\\Skype.exe\n"
                        "?:\\Utils\\Dev\\Git\\**\n"
                        "D:\\**\\Programs\\**\n"),
            wildcardApp("C:\\Utils\\Firefox\\Bin\\firefox.exe"),
    });

    conf.resetEdited(FirewallConf::AllEdited);

    ConfBuffer confBuf;

    if (!confBuf.writeConf(conf, &testApps, &envManager)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data() + DriverCommon::confIoConfOff();

    ASSERT_FALSE(DriverCommon::confIp4InRange(data, 0, true));
    ASSERT_FALSE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("9.255.255.255")));
    ASSERT_FALSE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("11.0.0.0")));
    ASSERT_TRUE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("10.0.0.0")));
    ASSERT_TRUE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("169.254.100.100")));
    ASSERT_TRUE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("192.168.255.255")));
    ASSERT_FALSE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("193.0.0.0")));
    ASSERT_TRUE(DriverCommon::confIp4InRange(data, NetFormatUtil::textToIp4("239.255.255.250")));
    ASSERT_TRUE(DriverCommon::confIp6InRange(data, NetFormatUtil::textToIp6("::1")));
    ASSERT_FALSE(DriverCommon::confIp6InRange(data, NetFormatUtil::textToIp6("::2")));
    ASSERT_TRUE(DriverCommon::confIp6InRange(data, NetFormatUtil::textToIp6("::ffff:0:2")));
    ASSERT_FALSE(DriverCommon::confIp6InRange(data, NetFormatUtil::textToIp6("65::")));
    ASSERT_FALSE(DriverCommon::confIp6InRange(data, NetFormatUtil::textToIp6("2001::1")));

    ASSERT_TRUE(DriverCommon::confAppFind(data, "System").data.flags.found);

    ASSERT_TRUE(DriverCommon::confAppFind(data, "C:\\Program Files\\Skype\\Phone\\Skype.exe")
                    .data.flags.found);
    ASSERT_TRUE(DriverCommon::confAppFind(data, "C:\\Utils\\Dev\\Git\\git.exe").data.flags.found);
    ASSERT_TRUE(
            DriverCommon::confAppFind(data, "D:\\Utils\\Dev\\Git\\bin\\git.exe").data.flags.found);
    ASSERT_TRUE(DriverCommon::confAppFind(data, "D:\\My\\Programs\\Test.exe").data.flags.found);

    ASSERT_FALSE(DriverCommon::confAppFind(data, "C:\\Program Files\\Test.exe").data.flags.found);

    const auto firefoxData =
            DriverCommon::confAppFind(data, "C:\\Utils\\Firefox\\Bin\\firefox.exe");
    ASSERT_EQ(firefoxData.data.groups, 0u); // in no Group
}

TEST_F(ConfUtilTest, proxiesWrite)
{
#if defined(FORT_WIN7_COMPAT)
    constexpr bool proxyEnabled = false; // no Proxy relay
#else
    constexpr bool proxyEnabled = true;
#endif

    EnvManager envManager;
    FirewallConf conf;

    const TestApps testApps(QList<App> {});

    conf.resetEdited(FirewallConf::AllEdited);
    conf.setProxyEnabled(true);

    ConfDriverState state = {
        .proxies = { .relay_ports = { .tcp_port4 = 1080,
                             .tcp_port6 = 1081,
                             .udp_port4 = 1090,
                             .udp_port6 = 1091 },
                .locals_mask = 0x5,
                .loopback_mask = 0x9,
                .ipv6_mask = 0x3,
                .udp_mask = 0x6 },
    };
    state.proxies.zones[1] = { .accept_mask = 0x8, .reject_mask = 0x10 };

    HostRefs hostRefs;

    ConfBuffer confBuf;
    confBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(confBuf.writeConf(conf, &testApps, &envManager, state));

    const auto drvConf = PCFORT_CONF(confBuf.data() + DriverCommon::confIoConfOff());

    ASSERT_FALSE(drvConf->proxy_apps); // no Apps

    ASSERT_EQ(bool(drvConf->flags.proxy_enabled), proxyEnabled);
    ASSERT_EQ(drvConf->proxies.relay_ports.tcp_port4, 1080);
    ASSERT_EQ(drvConf->proxies.relay_ports.tcp_port6, 1081);
    ASSERT_EQ(drvConf->proxies.relay_ports.udp_port4, 1090);
    ASSERT_EQ(drvConf->proxies.relay_ports.udp_port6, 1091);
    ASSERT_EQ(drvConf->proxies.locals_mask, 0x5u);
    ASSERT_EQ(drvConf->proxies.loopback_mask, 0x9u);
    ASSERT_EQ(drvConf->proxies.ipv6_mask, 0x3u);
    ASSERT_EQ(drvConf->proxies.udp_mask, 0x6u);
    ASSERT_EQ(drvConf->proxies.zones[1].accept_mask, 0x8u);
    ASSERT_EQ(drvConf->proxies.zones[1].reject_mask, 0x10u);

    // The Proxy's Zones aren't referenced without its Apps
    ASSERT_EQ(hostRefs.zonesMask(), 0u);

    // Flags only
    ConfBuffer flagsBuf;
    flagsBuf.writeFlags(conf, state);

    ASSERT_EQ(bool(PCFORT_CONF_FLAGS(flagsBuf.data())->proxy_enabled), proxyEnabled);

    conf.setProxyEnabled(false);
    flagsBuf.writeFlags(conf, state);

    ASSERT_FALSE(PCFORT_CONF_FLAGS(flagsBuf.data())->proxy_enabled);
}

TEST_F(ConfUtilTest, bindsWrite)
{
    EnvManager envManager;
    FirewallConf conf;

    App app;
    app.appPath = "C:\\App\\bound.exe";
    app.bindId = 2;

    conf.resetEdited(FirewallConf::AllEdited);

    ConfDriverState state;
    state.binds.udp_mask = 0x2;
    state.binds.ip4[1] = 0x0A080002;

    const auto writeConf = [&](ConfBuffer &confBuf, const TestApps &testApps) {
        return confBuf.writeConf(conf, &testApps, &envManager, state);
    };

    ConfBuffer confBuf;
    ASSERT_TRUE(writeConf(confBuf, TestApps({ app })));

    const char *data = confBuf.data() + DriverCommon::confIoConfOff();
    ASSERT_TRUE(PCFORT_CONF(data)->bind_apps);
    ASSERT_EQ(PCFORT_CONF(data)->binds.udp_mask, 0x2u);
    ASSERT_EQ(PCFORT_CONF(data)->binds.ip4[1], 0x0A080002u);
    ASSERT_EQ(DriverCommon::confAppFind(data, app.appPath).data.bind_id, 2);

    // Without the bound Apps
    ConfBuffer emptyBuf;
    ASSERT_TRUE(writeConf(emptyBuf, TestApps(QList<App> {})));
    ASSERT_FALSE(PCFORT_CONF(emptyBuf.data() + DriverCommon::confIoConfOff())->bind_apps);
}

TEST_F(ConfUtilTest, defaultProxyWrite)
{
    EnvManager envManager;
    FirewallConf conf;

    App defaultApp;
    defaultApp.appPath = "C:\\App\\default.exe";
    defaultApp.proxyId = App::ProxyIdDefault;

    App ownApp;
    ownApp.appPath = "C:\\App\\own.exe";
    ownApp.proxyId = 3;

    const TestApps testApps({ defaultApp, ownApp });

    const auto appProxyId = [&](const ConfBuffer &confBuf, const char *appPath) {
        const char *data = confBuf.data() + DriverCommon::confIoConfOff();
        return DriverCommon::confAppFind(data, appPath).data.proxy_id;
    };

    const auto proxyApps = [](const ConfBuffer &confBuf) {
        return bool(PCFORT_CONF(confBuf.data() + DriverCommon::confIoConfOff())->proxy_apps);
    };

    conf.resetEdited(FirewallConf::AllEdited);
    conf.setDefaultProxy({ .proxyId = 2 });

    ConfDriverState state;
    state.proxies.zones[1] = { .accept_mask = 0x1 };
    state.proxies.zones[2] = { .reject_mask = 0x2 };
    state.proxies.zones[3] = { .accept_mask = 0x4 }; // of no App

    HostRefs hostRefs;

    ConfBuffer confBuf;
    confBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(confBuf.writeConf(conf, &testApps, &envManager, state));

    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\default.exe"), 2);
    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\own.exe"), 3);
    ASSERT_TRUE(proxyApps(confBuf));

    // The DNS answers' IPs are added to the Zones of the Apps' Proxies
    ASSERT_EQ(hostRefs.zonesMask(), 0x3u);

    // Without the default Proxy
    conf.setDefaultProxy({});

    ConfBuffer offBuf;
    offBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(offBuf.writeConf(conf, &testApps, &envManager, state));

    ASSERT_EQ(appProxyId(offBuf, "C:\\App\\default.exe"), 0);
    ASSERT_EQ(appProxyId(offBuf, "C:\\App\\own.exe"), 3);
    ASSERT_TRUE(proxyApps(offBuf)); // by the own Proxy
    ASSERT_EQ(hostRefs.zonesMask(), 0x2u);

    // The default Proxy's App only
    const TestApps defaultApps({ defaultApp });

    ConfBuffer noProxyBuf;
    ASSERT_TRUE(noProxyBuf.writeConf(conf, &defaultApps, &envManager));

    ASSERT_FALSE(proxyApps(noProxyBuf));

    conf.setDefaultProxy({ .proxyId = 2 });

    ConfBuffer defaultBuf;
    ASSERT_TRUE(defaultBuf.writeConf(conf, &defaultApps, &envManager));

    ASSERT_TRUE(proxyApps(defaultBuf));
}

TEST_F(ConfUtilTest, defaultProxyAllProgramsWrite)
{
    EnvManager envManager;
    FirewallConf conf;

    App unsetApp;
    unsetApp.appPath = "C:\\App\\unset.exe";

    App noneApp;
    noneApp.appPath = "C:\\App\\none.exe";
    noneApp.proxyId = App::ProxyIdNone;

    App ownApp;
    ownApp.appPath = "C:\\App\\own.exe";
    ownApp.proxyId = 3;

    const TestApps testApps({ unsetApp, noneApp, ownApp });

    ConfDriverState state;
    state.proxies.zones[1] = { .accept_mask = 0x1 };

    conf.resetEdited(FirewallConf::AllEdited);

    const auto appProxyId = [](const ConfBuffer &confBuf, const char *appPath) {
        const char *data = confBuf.data() + DriverCommon::confIoConfOff();
        return DriverCommon::confAppFind(data, appPath).data.proxy_id;
    };

    const auto isProxyUnset = [](const ConfBuffer &confBuf, const char *appPath) {
        const char *data = confBuf.data() + DriverCommon::confIoConfOff();
        return DriverCommon::confAppFind(data, appPath).data.flags.proxy_unset != 0;
    };

    // Of the Programs selecting it only
    conf.setDefaultProxy({ .proxyId = 2 });

    HostRefs hostRefs;

    ConfBuffer confBuf;
    confBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(confBuf.writeConf(conf, &testApps, &envManager, state));

    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\unset.exe"), 0);
    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\none.exe"), 0);
    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\own.exe"), 3);
    ASSERT_EQ(appProxyId(confBuf, "C:\\App\\unknown.exe"), 0);
    ASSERT_EQ(hostRefs.zonesMask(), 0u);

    // Of all Programs
    conf.setDefaultProxy({ .allPrograms = true, .proxyId = 2 });

    ConfBuffer allBuf;
    allBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(allBuf.writeConf(conf, &testApps, &envManager, state));

    ASSERT_EQ(appProxyId(allBuf, "C:\\App\\unset.exe"), 2);
    ASSERT_EQ(appProxyId(allBuf, "C:\\App\\none.exe"), 0);
    ASSERT_EQ(appProxyId(allBuf, "C:\\App\\own.exe"), 3);
    ASSERT_EQ(appProxyId(allBuf, "C:\\App\\unknown.exe"), 2);
    ASSERT_TRUE(isProxyUnset(allBuf, "C:\\App\\unset.exe"));
    ASSERT_FALSE(isProxyUnset(allBuf, "C:\\App\\none.exe"));
    ASSERT_FALSE(isProxyUnset(allBuf, "C:\\App\\own.exe"));
    ASSERT_TRUE(isProxyUnset(allBuf, "C:\\App\\unknown.exe"));
    ASSERT_EQ(hostRefs.zonesMask(), 0x1u);

    // Without the Programs in the list
    const TestApps noApps(QList<App> {});

    ConfBuffer unknownBuf;
    unknownBuf.setHostRefs(&hostRefs);
    ASSERT_TRUE(unknownBuf.writeConf(conf, &noApps, &envManager, state));

    ASSERT_TRUE(PCFORT_CONF(unknownBuf.data() + DriverCommon::confIoConfOff())->proxy_apps);
    ASSERT_EQ(appProxyId(unknownBuf, "C:\\App\\unknown.exe"), 2);
    ASSERT_EQ(hostRefs.zonesMask(), 0x1u);

    // The switched off one
    conf.setDefaultProxy({ .allPrograms = true });

    ConfBuffer offBuf;
    ASSERT_TRUE(offBuf.writeConf(conf, &testApps, &envManager));

    ASSERT_EQ(appProxyId(offBuf, "C:\\App\\unset.exe"), 0);
    ASSERT_EQ(appProxyId(offBuf, "C:\\App\\unknown.exe"), 0);
}

TEST_F(ConfUtilTest, stringCmp)
{
    const auto stringCmp = [](const wchar_t *s1, int n1, const wchar_t *s2, int n2,
                                   UINT16 &common_n) {
        FORT_STRING_CMP_ARG sca = {
            .s1 = s1,
            .s2 = s2,
            .n1 = UINT16(n1),
            .n2 = UINT16(n2),
        };

        const int res = fort_string_cmp(&sca);
        common_n = sca.common_n;
        return res;
    };

    UINT16 common_n;

    // Equal
    ASSERT_EQ(stringCmp(L"abc", 3, L"abc", 3, common_n), 0);
    ASSERT_EQ(common_n, 3);

    // Prefix is less
    ASSERT_LT(stringCmp(L"ab", 2, L"abc", 3, common_n), 0);
    ASSERT_EQ(common_n, 2);

    ASSERT_GT(stringCmp(L"abcd", 4, L"abc", 3, common_n), 0);
    ASSERT_EQ(common_n, 3);

    // Different chars
    ASSERT_LT(stringCmp(L"abx", 3, L"aby", 3, common_n), 0);
    ASSERT_EQ(common_n, 2);

    // UTF-16 code units, not bytes: 'z' (0x007A) < 'я' (0x044F)
    ASSERT_LT(stringCmp(L"z", 1, L"я", 1, common_n), 0);
    ASSERT_EQ(common_n, 0);

    // Only the given length is compared
    ASSERT_EQ(stringCmp(L"abcdef", 3, L"abc", 3, common_n), 0);
    ASSERT_EQ(common_n, 3);

    // Empty
    ASSERT_LT(stringCmp(L"", 0, L"a", 1, common_n), 0);
    ASSERT_EQ(common_n, 0);
}

TEST_F(ConfUtilTest, confAppPrefixFind)
{
    EnvManager envManager;
    FirewallConf conf;

    const TestApps testApps({
            wildcardApp("C:\\A\\**\n"
                        "C:\\Я\\**\n"),
            wildcardApp("C:\\A\\B\\**\n"
                        "C:\\A\\C\\**\n"
                        "C:\\A\\D\\**\n"
                        "C:\\A\\Z\\**\n"
                        "C:\\Z\\**\n",
                    /*blocked=*/true),
    });

    conf.resetEdited(FirewallConf::AllEdited);

    ConfBuffer confBuf;

    if (!confBuf.writeConf(conf, &testApps, &envManager)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    const char *data = confBuf.data() + DriverCommon::confIoConfOff();

    const auto appFind = [&](const QString &path) { return DriverCommon::confAppFind(data, path); };

    // The masks check their files' changes
    ASSERT_TRUE(PCFORT_CONF(data)->file_checks);

    // Nested prefixes
    ASSERT_TRUE(appFind("C:\\A\\e.exe").data.flags.found);
    ASSERT_FALSE(appFind("C:\\A\\e.exe").data.flags.blocked);

    ASSERT_TRUE(appFind("C:\\A\\B\\x.exe").data.flags.blocked);
    ASSERT_TRUE(appFind("C:\\A\\Z\\y.exe").data.flags.blocked);

    // Non-Latin prefix is sorted by UTF-16 code units
    ASSERT_TRUE(appFind("C:\\Я\\x.exe").data.flags.found);
    ASSERT_FALSE(appFind("C:\\Я\\x.exe").data.flags.blocked);

    ASSERT_TRUE(appFind("C:\\Z\\x.exe").data.flags.blocked);

    // Path shorter than the prefix
    ASSERT_FALSE(appFind("C:\\A").data.flags.found);

    ASSERT_FALSE(appFind("C:\\B\\x.exe").data.flags.found);
}

// The Programs checked by the process's file: of a publisher, with a snapshot, the publishers'
// masks; the trusted publisher 4
void ConfUtilTest::writeAppFileConf(ConfBuffer &confBuf)
{
    EnvManager envManager;
    FirewallConf conf;

    App exactApp;
    exactApp.publisherId = 1;
    exactApp.blocked = true;
    exactApp.appPath = "C:\\Exact\\a.exe";

    App snapshotApp;
    snapshotApp.blocked = true;
    snapshotApp.appPath = "C:\\Exact\\snapshot.exe";
    snapshotApp.fileSnapshot.version = "1.0";

    App plainApp;
    plainApp.blocked = true;
    plainApp.appPath = "C:\\Exact\\plain.exe";

    const QList<App> apps = {
        exactApp,
        snapshotApp,
        plainApp,
        publisherApp(1, "C:\\Pub\\**\n"),
        publisherApp(1, "C:\\Pub\\Sub\\*.exe\n", /*blocked=*/true),
        publisherApp(4, "C:\\Pub4\\**\n", /*blocked=*/true),
        wildcardApp("C:\\Other\\**\n"),
    };

    const TestApps testApps(apps, /*trustedPublisherIds=*/ { 4 });

    conf.resetEdited(FirewallConf::AllEdited);

    if (!confBuf.writeConf(conf, &testApps, &envManager)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }
}

TEST_F(ConfUtilTest, confAppFileFind)
{
    ConfBuffer confBuf;
    writeAppFileConf(confBuf);

    const char *data = confBuf.data() + DriverCommon::confIoConfOff();

    const auto appFind = [&](const QString &path, quint16 publisherId, bool changed = false) {
        const FORT_APP_FILE file = { .changed = changed, .publisher_id = publisherId };
        return DriverCommon::confAppFileFind(
                data, path, DriverCommon::confAppFind(data, path), file);
    };

    ASSERT_TRUE(PCFORT_CONF(data)->file_checks);

    // Exact path with a snapshot: the changed file doesn't match
    ASSERT_TRUE(appFind("C:\\Exact\\snapshot.exe", 0).data.flags.blocked);
    {
        const FORT_CONF_APP_FIND_RESULT app =
                appFind("C:\\Exact\\snapshot.exe", 0, /*changed=*/true);
        ASSERT_FALSE(app.data.flags.found);
        ASSERT_TRUE(app.data.flags.file_changed);
        ASSERT_FALSE(app.data.flags.publisher_mismatch);
    }

    // Exact path without a snapshot: the file's changes aren't checked
    ASSERT_TRUE(appFind("C:\\Exact\\plain.exe", 0, /*changed=*/true).data.flags.blocked);

    // Exact path of the publisher
    ASSERT_TRUE(appFind("C:\\Exact\\a.exe", 1).data.flags.blocked);
    ASSERT_TRUE(appFind("C:\\Exact\\a.exe", 1, /*changed=*/true).data.flags.blocked);

    // Exact path of another publisher or of an unsigned file
    {
        const FORT_CONF_APP_FIND_RESULT app = appFind("C:\\Exact\\a.exe", 2);
        ASSERT_FALSE(app.data.flags.found);
        ASSERT_TRUE(app.data.flags.publisher_mismatch);
    }
    ASSERT_TRUE(appFind("C:\\Exact\\a.exe", 0).data.flags.publisher_mismatch);

    // Prefix of the publisher
    ASSERT_TRUE(appFind("C:\\Pub\\x.exe", 1).data.flags.found);
    ASSERT_FALSE(appFind("C:\\Pub\\x.exe", 1).data.flags.blocked);

    // The narrower wildcard comes first
    ASSERT_TRUE(appFind("C:\\Pub\\Sub\\y.exe", 1).data.flags.blocked);
    ASSERT_FALSE(appFind("C:\\Pub\\Sub\\Deep\\y.exe", 1).data.flags.blocked);

    // Masks of the publisher only: another publisher's or an unsigned file doesn't match
    for (const quint16 publisherId : { 0, 3 }) {
        const FORT_CONF_APP_FIND_RESULT app = appFind("C:\\Pub\\x.exe", publisherId);
        ASSERT_FALSE(app.data.flags.found);
        ASSERT_TRUE(app.data.flags.publisher_mismatch);
        ASSERT_EQ(app.data.app_id, 0);
    }

    // The path isn't listed
    ASSERT_FALSE(appFind("D:\\any.exe", 1).data.flags.found);
    ASSERT_FALSE(appFind("D:\\any.exe", 1).data.flags.publisher_mismatch);

    // The trusted publisher's file under another publisher's mask
    ASSERT_TRUE(appFind("C:\\Pub\\x.exe", 4).data.flags.found);
    ASSERT_EQ(appFind("C:\\Pub\\x.exe", 4).data.app_id, 0);

    // All files of the trusted publisher are allowed
    ASSERT_TRUE(appFind("D:\\any.exe", 4).data.flags.found);
    ASSERT_FALSE(appFind("D:\\any.exe", 4).data.flags.blocked);
    ASSERT_EQ(appFind("D:\\any.exe", 4).data.app_id, 0);

    // The publisher's mask of a Program wins
    ASSERT_TRUE(appFind("C:\\Pub4\\x.exe", 4).data.flags.blocked);

    // The path wins: also when its file doesn't match
    ASSERT_TRUE(appFind("C:\\Exact\\plain.exe", 4).data.flags.blocked);
    ASSERT_TRUE(appFind("C:\\Exact\\a.exe", 4).data.flags.publisher_mismatch);

    // A mask's files are checked against their snapshots, a publisher's mask's files aren't
    ASSERT_TRUE(appFind("C:\\Other\\z.exe", 0, /*changed=*/true).data.flags.file_changed);
    ASSERT_TRUE(appFind("C:\\Pub\\x.exe", 1, /*changed=*/true).data.flags.found);
}

TEST_F(ConfUtilTest, confAppFileUnverified)
{
    ConfBuffer confBuf;
    writeAppFileConf(confBuf);

    const char *data = confBuf.data() + DriverCommon::confIoConfOff();

    const auto appFind = [&](const QString &path) {
        return DriverCommon::confAppFileFind(
                data, path, DriverCommon::confAppFind(data, path), { .unverified = true });
    };

    // The Programs checking their files don't match it
    for (const auto path : { "C:\\Exact\\snapshot.exe", "C:\\Exact\\a.exe" }) {
        const FORT_CONF_APP_FIND_RESULT app = appFind(path);
        ASSERT_FALSE(app.data.flags.found);
        ASSERT_TRUE(app.data.flags.file_unverified);
        ASSERT_FALSE(app.data.flags.publisher_mismatch);
        ASSERT_FALSE(app.data.flags.file_changed);
    }
    ASSERT_TRUE(appFind("C:\\Exact\\plain.exe").data.flags.blocked);

    // Nor the trusted publishers
    ASSERT_FALSE(appFind("D:\\any.exe").data.flags.found);
    ASSERT_FALSE(appFind("D:\\any.exe").data.flags.file_unverified);

    // Nor the publishers' masks
    ASSERT_FALSE(appFind("C:\\Pub\\x.exe").data.flags.found);
    ASSERT_TRUE(appFind("C:\\Pub\\x.exe").data.flags.file_unverified);

    // Nor the masks checking their files
    ASSERT_TRUE(appFind("C:\\Other\\z.exe").data.flags.file_unverified);
}

// The Default Proxy for all programs is of the ones not in the list after their file's check too
TEST_F(ConfUtilTest, confAppFileUnknownProxy)
{
    EnvManager envManager;
    FirewallConf conf;

    const TestApps testApps({ publisherApp(1, "C:\\Pub\\**\n") }, /*trustedPublisherIds=*/ { 4 });

    conf.resetEdited(FirewallConf::AllEdited);
    conf.setDefaultProxy({ .allPrograms = true, .proxyId = 3 });

    ConfBuffer confBuf;
    ASSERT_TRUE(confBuf.writeConf(conf, &testApps, &envManager));

    const char *data = confBuf.data() + DriverCommon::confIoConfOff();

    const auto checkProxy = [&](const QString &path, const FORT_APP_FILE &file) {
        const FORT_CONF_APP_FIND_RESULT app = DriverCommon::confAppFileFind(
                data, path, DriverCommon::confAppFind(data, path), file);

        ASSERT_EQ(app.data.proxy_id, 3);
        ASSERT_TRUE(app.data.flags.proxy_unset);
    };

    for (const char *path : { "D:\\any.exe", "C:\\Pub\\x.exe" }) {
        SCOPED_TRACE(path);
        checkProxy(path, { .publisher_id = 0 }); // of no or another publisher
        checkProxy(path, { .publisher_id = 4 }); // of the trusted publisher
        checkProxy(path, { .unverified = true });
    }
}

TEST_F(ConfUtilTest, confAppPublisherProxyDiffers)
{
    EnvManager envManager;
    FirewallConf conf;

    App prefixApp = publisherApp(1, "C:\\Proxied\\**\n");
    prefixApp.proxyId = 2;

    App wildApp = publisherApp(2, "C:\\Default\\*.exe\n");
    wildApp.proxyId = App::ProxyIdDefault;

    App maskApp = wildcardApp("C:\\Other\\**\n");
    maskApp.proxyId = 2;

    App noProxyApp = publisherApp(3, "C:\\NoProxy\\**\n");
    noProxyApp.proxyId = App::ProxyIdNone;

    // The trusted publisher's files go by the unknown programs' Proxy
    const TestApps testApps(
            { publisherApp(1, "C:\\Unset\\**\n"), prefixApp, wildApp, maskApp, noProxyApp },
            /*trustedPublisherIds=*/ { 4 });

    ConfBuffer confBuf;

    const auto writeDefaultProxy = [&](const DefaultProxy &defaultProxy) {
        conf.resetEdited(FirewallConf::AllEdited);
        conf.setDefaultProxy(defaultProxy);

        ASSERT_TRUE(confBuf.writeConf(conf, &testApps, &envManager));
    };

    const auto proxyDiffers = [&](const char *path, bool direct = false) {
        return DriverCommon::confAppPublisherProxyDiffers(
                confBuf.data() + DriverCommon::confIoConfOff(), path, direct);
    };

    // The unknown programs go directly
    writeDefaultProxy({ .proxyId = 3 });

    ASSERT_TRUE(proxyDiffers("C:\\Proxied\\Sub\\x.exe"));
    ASSERT_TRUE(proxyDiffers("C:\\Default\\x.exe"));

    ASSERT_FALSE(proxyDiffers("C:\\NoProxy\\x.exe"));
    ASSERT_FALSE(proxyDiffers("C:\\Unset\\x.exe"));
    ASSERT_FALSE(proxyDiffers("C:\\Other\\x.exe"));
    ASSERT_FALSE(proxyDiffers("D:\\any.exe"));

    // ... by the Default Proxy for all programs
    writeDefaultProxy({ .allPrograms = true, .proxyId = 3 });

    ASSERT_TRUE(proxyDiffers("C:\\Proxied\\Sub\\x.exe"));
    ASSERT_TRUE(proxyDiffers("C:\\NoProxy\\x.exe"));

    // The direct connection isn't changed by "No Proxy"
    ASSERT_TRUE(proxyDiffers("C:\\Proxied\\Sub\\x.exe", /*direct=*/true));
    ASSERT_FALSE(proxyDiffers("C:\\NoProxy\\x.exe", /*direct=*/true));

    ASSERT_FALSE(proxyDiffers("C:\\Default\\x.exe"));
    ASSERT_FALSE(proxyDiffers("C:\\Unset\\x.exe"));
    ASSERT_FALSE(proxyDiffers("C:\\Other\\x.exe"));
    ASSERT_FALSE(proxyDiffers("D:\\any.exe"));
}

TEST_F(ConfUtilTest, appTextPathMatched)
{
    const QString text = "# C:\\Comment\\a.exe\n"
                         "C:\\Exact\\a.exe\n"
                         "\n"
                         "  C:\\Prefix\\**\n"
                         "\"C:\\Wild\\*.exe\"\n";

    const QStringList lines = ConfUtil::appTextLines(text);

    const auto matched = [&](const char *path) {
        return ConfUtil::appTextPathMatched(lines, FileUtil::normalizePath(path));
    };

    ASSERT_TRUE(matched("C:\\Exact\\A.exe"));
    ASSERT_FALSE(matched("C:\\Exact\\b.exe"));
    ASSERT_TRUE(matched("C:\\Prefix\\Sub\\b.exe"));
    ASSERT_FALSE(matched("C:\\PrefixB\\b.exe"));
    ASSERT_TRUE(matched("C:\\Wild\\c.exe"));
    ASSERT_FALSE(matched("C:\\Wild\\c.dll"));
    ASSERT_FALSE(matched("C:\\Comment\\a.exe"));
}

TEST_F(ConfUtilTest, checkEnvManager)
{
    EnvManager envManager;

    envManager.setCachedEnvVar("a", "a");
    envManager.setCachedEnvVar("b", "b");
    envManager.setCachedEnvVar("c", "c");

    ASSERT_EQ(envManager.expandString("%%%a%%b%%c%-%c%%b%%a%%%"), "%abc-cba%");

    envManager.setCachedEnvVar("d", "%e%");
    envManager.setCachedEnvVar("e", "%f%");
    envManager.setCachedEnvVar("f", "%d%");

    ASSERT_EQ(envManager.expandString("%d%"), QString());

    envManager.setCachedEnvVar("d", "%e%");
    envManager.setCachedEnvVar("e", "%f%");
    envManager.setCachedEnvVar("f", "%a%");

    ASSERT_EQ(envManager.expandString("%d%"), "a");

    /* The HOME is not set on Windows by default */
    const auto systemRoot = qEnvironmentVariable("SystemRoot");
    ASSERT_FALSE(systemRoot.isEmpty());
    ASSERT_EQ(envManager.expandString("%SystemRoot%"), systemRoot);
}

TEST_F(ConfUtilTest, groupsWriteRead)
{
    static Group g_groups[] = {
        { .enabled = true, .exclusive = false, .groupId = 1, .ruleId = 5 },
        { .enabled = false, .exclusive = false, .groupId = 2, .ruleId = 6 },
        { .enabled = true, .exclusive = true, .groupId = 3 },
        { .enabled = false, .exclusive = true, .groupId = 4 },
        { .enabled = true, .exclusive = false, .groupId = 7, .ruleId = 9 },
        { .enabled = true, .exclusive = true, .groupId = 31, .ruleId = 10 },
        { .enabled = false, .exclusive = false, .groupId = 32, .ruleId = 11 },
        { .enabled = true, .exclusive = false, .groupId = 33 }, // out of range
    };

    class TestGroups : public ConfGroupsWalker
    {
    public:
        bool walkGroups(const std::function<walkGroupsCallback> &func) const override
        {
            for (Group &group : g_groups) {
                if (!func(group))
                    return false;
            }
            return true;
        }
    };

    ConfBuffer confBuf;
    TestGroups testGroups;

    // The active Group 20 doesn't exist
    confBuf.writeGroups(testGroups, /*activeMask=*/(1u << 30) | (1u << 19) | 0b1000101u);
    ASSERT_EQ(size_t(confBuf.buffer().size()), sizeof(FORT_CONF_GROUPS));

    const char *data = confBuf.buffer().constData();

    PCFORT_CONF_GROUPS confGroups = PCFORT_CONF_GROUPS(data);

    // Bit N is Group id N + 1
    ASSERT_EQ(confGroups->mask, (1u << 31) | (1u << 30) | 0b1001111u);
    ASSERT_EQ(confGroups->enabled_mask, (1u << 30) | 0b1000101u);
    ASSERT_EQ(confGroups->exclusive_mask, (1u << 30) | 0b0001100u);

    ASSERT_EQ(confGroups->rule_ids[0], 5);
    ASSERT_EQ(confGroups->rule_ids[1], 6);
    ASSERT_EQ(confGroups->rule_ids[2], 0);
    ASSERT_EQ(confGroups->rule_ids[6], 9);
    ASSERT_EQ(confGroups->rule_ids[30], 10);
    ASSERT_EQ(confGroups->rule_ids[31], 11);

#define TEST_GROUP_BIT(id) (quint32(1) << ((id) - 1))
#define TEST_BLOCKED(mask) DriverCommon::confGroupsMaskBlocked(data, (mask))

    ASSERT_FALSE(TEST_BLOCKED(0)); // not in any Group

    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(1))); // non-exclusive enabled
    ASSERT_TRUE(TEST_BLOCKED(TEST_GROUP_BIT(2))); // non-exclusive disabled
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(1) | TEST_GROUP_BIT(2)));

    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(3))); // exclusive enabled
    ASSERT_TRUE(TEST_BLOCKED(TEST_GROUP_BIT(4))); // exclusive disabled
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(3) | TEST_GROUP_BIT(4))); // any exclusive enabled

    ASSERT_TRUE(TEST_BLOCKED(TEST_GROUP_BIT(1) | TEST_GROUP_BIT(4)));
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(1) | TEST_GROUP_BIT(3)));
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(2) | TEST_GROUP_BIT(3))); // any Group enabled
    ASSERT_TRUE(TEST_BLOCKED(TEST_GROUP_BIT(2) | TEST_GROUP_BIT(4))); // no Group enabled
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(2) | TEST_GROUP_BIT(3) | TEST_GROUP_BIT(4)));

    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(20))); // removed Group is ignored

    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(31)));
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(2) | TEST_GROUP_BIT(31)));

    ASSERT_TRUE(TEST_BLOCKED(TEST_GROUP_BIT(32))); // the last Group id
    ASSERT_FALSE(TEST_BLOCKED(TEST_GROUP_BIT(1) | TEST_GROUP_BIT(32)));

#undef TEST_BLOCKED
#undef TEST_GROUP_BIT
}

TEST_F(ConfUtilTest, groupsRulesConnFiltered)
{
    static Rule g_rules[] = {
        { .blocked = true, .ruleId = 1, .ruleText = "1.1.1.1:80" },
        { .blocked = true, .ruleId = 2, .ruleText = "2.2.2.2:80" },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 2;

            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }
            return true;
        }
    };

    static Group g_groups[] = {
        { .enabled = true, .groupId = 1, .ruleId = 1 },
        { .enabled = false, .groupId = 2, .ruleId = 2 },
        { .enabled = true, .groupId = 3, .ruleId = 2 },
        { .enabled = true, .groupId = 4 },
    };

    class TestGroups : public ConfGroupsWalker
    {
    public:
        bool walkGroups(const std::function<walkGroupsCallback> &func) const override
        {
            for (Group &group : g_groups) {
                if (!func(group))
                    return false;
            }
            return true;
        }
    };

    TestRules testRules;
    ConfBuffer rulesBuf;
    ASSERT_TRUE(rulesBuf.writeRules(testRules));

    TestGroups testGroups;
    ConfBuffer groupsBuf;
    groupsBuf.writeGroups(testGroups, /*activeMask=*/0b1101u);

    const auto filtered = [&](const char *ip, quint32 groupsMask) -> quint16 {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
        };

        const DriverCommon::ConnFilterConf cf = {
            .drvRules = rulesBuf.data(),
            .drvGroups = groupsBuf.data(),
        };

        return DriverCommon::confGroupsRulesConnFiltered(cf, &conn, groupsMask) ? conn.rule_id : 0;
    };

    ASSERT_EQ(filtered("1.1.1.1", 0), 0); // not in any Group
    ASSERT_EQ(filtered("1.1.1.1", 0b0011u), 1);
    ASSERT_EQ(filtered("2.2.2.2", 0b0011u), 0); // the Group 2 is disabled
    ASSERT_EQ(filtered("2.2.2.2", 0b0111u), 2);
    ASSERT_EQ(filtered("2.2.2.2", 0b1000u), 0); // the Group 4 has no Rule
    ASSERT_EQ(filtered("3.3.3.3", 0b1111u), 0); // not filtered by the Rules
}

TEST_F(ConfUtilTest, speedLimitsWriteRead)
{
    static SpeedLimit g_limits[] = {
        { .enabled = true,
                .inbound = true,
                .limitId = 1,
                .packetLoss = 150,
                .latency = 20,
                .kbps = 1024,
                .bufferSize = 1000 },
        { .enabled = false, .limitId = 3, .kbps = 8 },
        { .enabled = true, .limitId = 5, .kbps = 0 }, // no limit
        { .enabled = true, .limitId = 31, .kbps = 64 },
        { .enabled = false, .limitId = 32, .kbps = 128 },
        { .enabled = true, .limitId = 33, .kbps = 64 }, // out of range
    };

    class TestSpeedLimits : public ConfSpeedLimitsWalker
    {
    public:
        bool walkSpeedLimits(const std::function<walkSpeedLimitsCallback> &func) const override
        {
            for (const SpeedLimit &limit : g_limits) {
                if (!func(limit))
                    return false;
            }
            return true;
        }
    };

    ConfBuffer confBuf;
    TestSpeedLimits testLimits;

    confBuf.writeSpeedLimits(testLimits, /*activeMask=*/(1u << 30) | (1u << 4) | 0b001u);
    ASSERT_EQ(size_t(confBuf.buffer().size()), sizeof(FORT_CONF_SPEED_LIMITS));

    PCFORT_CONF_SPEED_LIMITS confLimits = PCFORT_CONF_SPEED_LIMITS(confBuf.buffer().constData());

    // Bit N is Speed Limit id N + 1
    ASSERT_EQ(confLimits->mask, (1u << 31) | (1u << 30) | 0b101u);
    ASSERT_EQ(confLimits->enabled_mask, (1u << 30) | 0b001u); // only the configured ones

    const FORT_SPEED_LIMIT &limit1 = confLimits->limits[0];
    ASSERT_EQ(limit1.plr, 150);
    ASSERT_EQ(limit1.latency_ms, 20u);
    ASSERT_EQ(limit1.buffer_bytes, 1000u);
    ASSERT_EQ(limit1.bps, 1024u * 1024 / 8);

    ASSERT_EQ(confLimits->limits[2].bps, 8u * 1024 / 8);
    ASSERT_EQ(confLimits->limits[4].bps, 0u);
    ASSERT_EQ(confLimits->limits[30].bps, 64u * 1024 / 8);
    ASSERT_EQ(confLimits->limits[31].bps, 128u * 1024 / 8); // the last Speed Limit id

    confBuf.writeSpeedLimitFlags(0b100u);
    ASSERT_EQ(size_t(confBuf.buffer().size()), sizeof(FORT_CONF_SPEED_LIMIT_FLAGS));

    PCFORT_CONF_SPEED_LIMIT_FLAGS confLimitFlags =
            PCFORT_CONF_SPEED_LIMIT_FLAGS(confBuf.buffer().constData());
    ASSERT_EQ(confLimitFlags->enabled_mask, 0b100u);
}

TEST_F(ConfUtilTest, rulesWriteRead)
{
    static Rule g_rules[] = {
        { .ruleId = 1, .ruleText = "1.1.1.1" },
        { .ruleId = 2, .ruleText = "2.2.2.2" },
        { .blocked = true, .ruleId = 3, .ruleText = "3.3.3.3" },
        { .ruleId = 4, .ruleText = "4.4.4.4" },
        { .ruleId = 5, .ruleText = "5.5.5.5" },
        { .ruleType = Rule::PresetRule, .ruleId = 6, .ruleText = "tcp(80)" },
        { .ruleType = Rule::PresetRule, .ruleId = 7, .ruleText = "udp(53)" },
        { .ruleType = Rule::PresetRule, .ruleId = 8, .ruleText = "dir(in)" },
        { .blocked = true, .ruleType = Rule::PresetRule, .ruleId = 9, .ruleText = "area(lan)" },
        { .blocked = true,
                .ruleType = Rule::PresetRule,
                .ruleId = 10,
                .ruleText = "area(localhost)" },
    };

    constexpr int MaxRuleId = 10;

    struct SubRule
    {
        quint16 ids[2]; // ruleId, subRuleId
    };

    static SubRule g_subRules[] = { // Sub Rules
        // Rule 1
        { 1, 6 }, { 1, 8 }, { 1, 9 },
        // Rule 2
        { 2, 7 },
        // Rule 5
        { 5, 7 }
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            NiceMock<MockSqliteStmt> stmt;
            const int subRulesCount = std::size(g_subRules);
            int subRulesIndex = 0;

            ON_CALL(stmt, step).WillByDefault([&]() -> SqliteStmt::StepResult {
                return (++subRulesIndex < subRulesCount) ? SqliteStmt::StepRow
                                                         : SqliteStmt::StepDone;
            });

            ON_CALL(stmt, columnInt).WillByDefault([&](int column) -> qint32 {
                Q_ASSERT(column >= 0 && column <= 1);
                Q_ASSERT(subRulesIndex > 0 && subRulesIndex <= subRulesCount);

                const SubRule &subRule = g_subRules[subRulesIndex - 1];
                return subRule.ids[column];
            });

            wra.maxRuleId = MaxRuleId;

            return ConfRuleManager::walkRulesMapByStmt(wra, stmt) && walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .inbound = true,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("4.4.4.4") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/4));
    }

    // Allowed Port
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("3.3.3.3") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
        ASSERT_FALSE(conn.act.blocked);
    }

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_UDP,
            .remote_port = 53,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("2.2.2.2") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/2));
    }

    // Blocked LocalHost
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .is_loopback = true,
            .ip_proto = IpProto_TCP,
            .remote_port = 3128,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("127.0.0.1") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/10));
        ASSERT_TRUE(conn.act.blocked);
    }
}

TEST_F(ConfUtilTest, rulesOneFilter)
{
    static Rule g_rules[] = {
        { .blocked = true, .ruleId = 1, .ruleText = "1.1.1.1:80" },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 1;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Blocked IP
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked IP, but Allowed Port
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
            .ip_proto = IpProto_TCP,
            .remote_port = 443,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .inbound = true,
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("2.2.2.2") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }
}

TEST_F(ConfUtilTest, rulesTwoFilters)
{
    static Rule g_rules[] = {
        {
                .blocked = true,
                .ruleId = 1,
                .ruleText = "104.21.5.235:443\n"
                            "172.67.154.192\n"
                            "127.0.0.1:=local_ip:dir(IN)\n"
                            "=port(999)\n",
        },
        {
                .blocked = true,
                .ruleId = 2,
                .ruleText = "=ip()",
        },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 2;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("2.2.2.2") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked IP
    {
        FORT_CONF_META_CONN conn = {
            .ip_proto = IpProto_TCP,
            .remote_port = 443,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("104.21.5.235") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked IP: Equal Local & Remote
    {
        const auto ip4 = NetFormatUtil::textToIp4("127.0.0.1");

        FORT_CONF_META_CONN conn = {
            .inbound = true,
            .ip_proto = IpProto_TCP,
            .local_ip = { .v4 = ip4 },
            .remote_ip = { .v4 = ip4 },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked Port: Equal Local & Remote
    {
        constexpr UINT16 port = 999;

        FORT_CONF_META_CONN conn = {
            .ip_proto = IpProto_UDP,
            .local_port = port,
            .remote_port = port,
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked IP: Any Equal Local & Remote
    {
        const auto ip4 = NetFormatUtil::textToIp4("127.0.0.1");

        FORT_CONF_META_CONN conn = {
            .ip_proto = IpProto_TCP,
            .local_ip = { .v4 = ip4 },
            .remote_ip = { .v4 = ip4 },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/2));
    }
}

TEST_F(ConfUtilTest, ruleProtocols)
{
    static Rule g_rules[] = {
        {
                .blocked = true,
                .ruleId = 1,
                .ruleText = "proto(ICMP, 47, 50-51)",
        },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 1;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Blocked: the list's and the range's protocols
    for (const int proto : { 1, 47, 50, 51 }) {
        FORT_CONF_META_CONN conn = {
            .ip_proto = UCHAR(proto),
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1)) << proto;
    }

    // Allowed: the other protocols
    for (const int proto : { int(IpProto_TCP), int(IpProto_UDP), 49, 52 }) {
        FORT_CONF_META_CONN conn = {
            .ip_proto = UCHAR(proto),
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1)) << proto;
    }
}

TEST_F(ConfUtilTest, ruleExclusiveTerminating)
{
    static Rule g_rules[] = {
        {
                .blocked = false,
                .exclusive = true,
                .terminate = true,
                .terminateBlocked = true,
                .ruleId = 1,
                .ruleText = "dir(OUT):area(LOCALHOST)",
        },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 1;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .is_loopback = true,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("127.0.0.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
        ASSERT_FALSE(conn.act.terminated);
    }

    // Blocked IP
    {
        FORT_CONF_META_CONN conn = {
            .remote_port = 443,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
        ASSERT_TRUE(conn.act.terminated);
    }
}

TEST_F(ConfUtilTest, ruleFilterActionOption)
{
    static Rule g_rules[] = {
        {
                .blocked = false,
                .ruleId = 1,
                .ruleText = "dir(IN):act(BLOCK)\n"
                            "area(LOCALHOST):act(BLOCK)\n"
                            "{ act(BLOCK) }:opt(LOG, ALERT):port(111)\n",
        },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 1;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Check the buffer
    const char *data = confBuf.data();

    // Blocked Direction
    {
        FORT_CONF_META_CONN conn = {
            .inbound = true,
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Allowed Direction
    {
        FORT_CONF_META_CONN conn = {
            .inbound = false,
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Blocked IP
    {
        FORT_CONF_META_CONN conn = {
            .is_loopback = true,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("127.0.0.1") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Allowed IP
    {
        FORT_CONF_META_CONN conn = {
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));
    }

    // Not filtered rule keeps the actions
    {
        FORT_CONF_META_CONN conn = {
            .act = { .blocked = false },
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnFiltered(data, &conn, /*ruleId=*/1));

        ASSERT_FALSE(conn.act.blocked);
        ASSERT_FALSE(conn.act.conn_log);
        ASSERT_FALSE(conn.act.conn_alert);
    }

    // Action in the block and Options
    {
        FORT_CONF_META_CONN conn = {
            .remote_port = 111,
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(data, &conn, /*ruleId=*/1));

        ASSERT_TRUE(conn.act.conn_log);
        ASSERT_TRUE(conn.act.conn_alert);
    }
}

TEST_F(ConfUtilTest, ruleZones)
{
    // Zones: 1 - "10.0.0.0/8", 2 - "10.1.0.0/16"
    constexpr quint32 zone1 = (1 << 0);
    constexpr quint32 zone2 = (1 << 1);

    static Rule g_rules[] = {
        { .blocked = false, .ruleId = 1, .zones = { .accept_mask = zone1 } },
        { .blocked = false, .ruleId = 2, .zones = { .reject_mask = zone2 } },
        { .blocked = false, .ruleId = 3, .zones = { .accept_mask = zone1, .reject_mask = zone2 } },
        {
                .blocked = true,
                .inlineZones = true,
                .ruleId = 4,
                .zones = { .accept_mask = zone1, .reject_mask = zone2 },
                .ruleText = "zones()",
        },
        {
                .blocked = true,
                .inlineZones = true,
                .ruleId = 5,
                .zones = { .accept_mask = zone1, .reject_mask = zone2 },
                .ruleText = "zones(ACCEPTED)",
        },
        {
                .blocked = true,
                .inlineZones = true,
                .ruleId = 6,
                .zones = { .accept_mask = zone1, .reject_mask = zone2 },
                .ruleText = "zones(REJECTED)",
        },
        {
                .blocked = true,
                .inlineZones = true,
                .ruleId = 7,
                .zones = { .reject_mask = zone2 },
                .ruleText = "zones()",
        },
    };

    class TestRules : public ConfRulesWalker
    {
    public:
        bool walkRules(
                WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
        {
            wra.maxRuleId = 7;

            return walkRulesLoop(func);
        }

    private:
        bool walkRulesLoop(const std::function<walkRulesCallback> &func) const
        {
            for (const auto &rule : g_rules) {
                if (!func(rule))
                    return false;
            }

            return true;
        }
    };

    TestRules testRules;

    ConfBuffer confBuf;

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    // Write the zones
    const auto zoneData = [](const QString &text) {
        IpRange ipRange;
        if (!ipRange.fromText(text)) {
            qCritical() << "Error:" << ipRange.errorLineAndMessageDetails();
            Q_UNREACHABLE();
        }

        ConfBuffer zoneBuf;
        zoneBuf.writeZone(ipRange);

        return zoneBuf.buffer();
    };

    const QList<QByteArray> zonesData = { zoneData("10.0.0.0/8"), zoneData("10.1.0.0/16") };
    const quint32 zonesDataSize = zonesData[0].size() + zonesData[1].size();

    ConfBuffer zonesBuf;
    zonesBuf.writeZones(zone1 | zone2, zone1 | zone2, zonesDataSize, zonesData);

    // Check the buffers
    const char *data = confBuf.data();
    const char *zones = zonesBuf.data();

    const auto connFiltered = [&](quint16 ruleId, const char *ip, FORT_CONF_META_CONN &conn) {
        conn = {
            .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
        };

        return DriverCommon::confRulesConnFiltered(data, &conn, ruleId, zones);
    };

    FORT_CONF_META_CONN conn;

    // Accept only: Rule's action
    {
        ASSERT_TRUE(connFiltered(/*ruleId=*/1, "10.2.2.2", conn));
        ASSERT_FALSE(conn.act.blocked);
        ASSERT_EQ(conn.act.zone_id, 1);

        ASSERT_FALSE(connFiltered(/*ruleId=*/1, "8.8.8.8", conn));
    }

    // Reject only: Rule's action, if not Rejected
    {
        ASSERT_FALSE(connFiltered(/*ruleId=*/2, "10.1.1.1", conn));

        ASSERT_TRUE(connFiltered(/*ruleId=*/2, "8.8.8.8", conn));
        ASSERT_FALSE(conn.act.blocked);
        ASSERT_EQ(conn.act.zone_id, 0);
    }

    // Accept and Reject: Rejected is ignored
    {
        ASSERT_FALSE(connFiltered(/*ruleId=*/3, "10.1.1.1", conn));

        ASSERT_TRUE(connFiltered(/*ruleId=*/3, "10.2.2.2", conn));
        ASSERT_FALSE(conn.act.blocked);
        ASSERT_EQ(conn.act.zone_id, 1);

        ASSERT_FALSE(connFiltered(/*ruleId=*/3, "8.8.8.8", conn));
    }

    // Inline Zones: Result
    {
        ASSERT_TRUE(connFiltered(/*ruleId=*/4, "10.2.2.2", conn));
        ASSERT_FALSE(connFiltered(/*ruleId=*/4, "10.1.1.1", conn));
        ASSERT_FALSE(connFiltered(/*ruleId=*/4, "8.8.8.8", conn));
    }

    // Inline Zones: Accepted, even if Rejected
    {
        ASSERT_TRUE(connFiltered(/*ruleId=*/5, "10.2.2.2", conn));
        ASSERT_TRUE(connFiltered(/*ruleId=*/5, "10.1.1.1", conn));
        ASSERT_FALSE(connFiltered(/*ruleId=*/5, "8.8.8.8", conn));
    }

    // Inline Zones: Rejected
    {
        ASSERT_TRUE(connFiltered(/*ruleId=*/6, "10.1.1.1", conn));
        ASSERT_FALSE(connFiltered(/*ruleId=*/6, "10.2.2.2", conn));
        ASSERT_FALSE(connFiltered(/*ruleId=*/6, "8.8.8.8", conn));
    }

    // Inline Zones: Reject only
    {
        ASSERT_FALSE(connFiltered(/*ruleId=*/7, "10.1.1.1", conn));
        ASSERT_TRUE(connFiltered(/*ruleId=*/7, "8.8.8.8", conn));
    }
}

namespace {

class TestRulesWalker : public ConfRulesWalker
{
public:
    explicit TestRulesWalker(const QList<Rule> &rules, quint16 maxRuleId) :
        m_maxRuleId(maxRuleId), m_rules(rules)
    {
    }

    void addRuleSet(quint16 ruleId, const QList<quint16> &subRuleIds)
    {
        const RuleSetInfo ruleSetInfo = {
            .index = quint32(m_ruleSetIds.size()),
            .count = quint8(subRuleIds.size()),
        };

        m_ruleSetMap.insert(ruleId, ruleSetInfo);
        m_ruleSetIds.append(subRuleIds);
    }

    bool walkRules(WalkRulesArgs &wra, const std::function<walkRulesCallback> &func) const override
    {
        wra.maxRuleId = m_maxRuleId;
        wra.ruleSetMap = m_ruleSetMap;
        wra.ruleSetIds = m_ruleSetIds;

        for (const auto &rule : m_rules) {
            if (!func(rule))
                return false;
        }

        return true;
    }

private:
    quint16 m_maxRuleId = 0;
    QList<Rule> m_rules;

    ruleset_map_t m_ruleSetMap;
    ruleid_arr_t m_ruleSetIds;
};

QByteArray writeTestRules(const TestRulesWalker &testRules, HostRefs *hostRefs = nullptr)
{
    ConfBuffer confBuf;
    if (hostRefs) {
        confBuf.setHostRefs(hostRefs);
    }

    if (!confBuf.writeRules(testRules)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    return confBuf.buffer();
}

QByteArray writeTestZone(const QString &text)
{
    IpRange ipRange;
    if (!ipRange.fromText(text)) {
        qCritical() << "Error:" << ipRange.errorLineAndMessageDetails();
        Q_UNREACHABLE();
    }

    ConfBuffer zoneBuf;
    zoneBuf.writeZone(ipRange);

    return zoneBuf.buffer();
}

QByteArray writeTestZones(quint32 zonesMask, const QList<QByteArray> &zonesData)
{
    quint32 zonesDataSize = 0;
    for (const auto &zoneData : zonesData) {
        zonesDataSize += zoneData.size();
    }

    ConfBuffer zonesBuf;
    zonesBuf.writeZones(zonesMask, zonesMask, zonesDataSize, zonesData);

    return zonesBuf.buffer();
}

}

TEST_F(ConfUtilTest, confValid)
{
    EnvManager envManager;
    FirewallConf conf;

    AddressGroup *lanGroup = conf.lanAddressGroup();
    lanGroup->setIncludeAll(true);
    lanGroup->setExcludeText(NetUtil::localIpNetworksText());

    const TestApps testApps({
            wildcardApp("C:\\Program Files\\Skype\\Phone\\Skype.exe\n"
                        "?:\\Utils\\Dev\\Git\\**\n"
                        "D:\\Programs\\**\n"),
            publisherApp(1, "C:\\Pub\\**\n"),
    });

    conf.resetEdited(FirewallConf::AllEdited);

    ConfBuffer confBuf;

    if (!confBuf.writeConf(conf, &testApps, &envManager)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }

    const QByteArray buf = confBuf.buffer();

    const auto confValid = [](const QByteArray &buf, quint32 len) {
        return DriverCommon::confIoValid(buf.data(), len);
    };

    const auto confRef = [](QByteArray &buf) { return &PFORT_CONF_IO(buf.data())->conf; };

    ASSERT_TRUE(confValid(buf, buf.size()));

    // Truncated
    ASSERT_FALSE(confValid(buf, buf.size() - 8));
    ASSERT_FALSE(confValid(buf, DriverCommon::confIoConfOff()));

    // Unordered offsets
    {
        QByteArray badBuf = buf;
        PFORT_CONF conf = confRef(badBuf);
        conf->wild_apps_off = conf->exe_apps_off + 4;

        ASSERT_FALSE(confValid(badBuf, badBuf.size()));
    }

    // Too many apps
    {
        QByteArray badBuf = buf;
        PFORT_CONF conf = confRef(badBuf);
        ASSERT_NE(conf->exe_apps_n, 0);
        ++conf->exe_apps_n;

        ASSERT_FALSE(confValid(badBuf, badBuf.size()));
    }

    {
        QByteArray badBuf = buf;
        PFORT_CONF conf = confRef(badBuf);
        ASSERT_NE(conf->publisher_apps_n, 0);
        ++conf->publisher_apps_n;

        ASSERT_FALSE(confValid(badBuf, badBuf.size()));
    }

    // Invalid app's path length
    {
        QByteArray badBuf = buf;
        PFORT_CONF conf = confRef(badBuf);
        PFORT_APP_ENTRY app_entry = PFORT_APP_ENTRY(conf->data + conf->exe_apps_off);
        app_entry->path_len = 0xFFFE;

        ASSERT_FALSE(confValid(badBuf, badBuf.size()));
    }

    // Invalid address group's offset
    {
        QByteArray badBuf = buf;
        PFORT_CONF conf = confRef(badBuf);
        quint32 *addr_group_offsets = (quint32 *) (conf->data + conf->addr_groups_off);
        addr_group_offsets[1] = conf->wild_apps_off;

        ASSERT_FALSE(confValid(badBuf, badBuf.size()));
    }
}

TEST_F(ConfUtilTest, addressListError)
{
    EnvManager envManager;
    FirewallConf conf;

    conf.inetAddressGroup()->setIncludeText("8.8.8.8\nbad");

    const TestApps testApps(QList<App> {});

    ConfBuffer confBuf;
    ASSERT_FALSE(confBuf.writeConf(conf, &testApps, &envManager));
    ASSERT_TRUE(confBuf.errorMessage().startsWith("Allow Addresses: Error at line 2:"));
}

TEST_F(ConfUtilTest, flagsToSave)
{
    FirewallConf conf;
    conf.resetEdited();
    ASSERT_TRUE(conf.flagsToSaveToVariant().toMap().isEmpty());

    const auto allKeys = conf.flagsToVariant().toMap().keys();

    const QStringList groupsKeys = { "activePeriodEnabled", "activePeriodId", "allowAllNew",
        "appAllowAll", "appBlockAll", "askToConnect", "blockInetTraffic", "blockLanTraffic",
        "blockTraffic", "defaultProxyAll", "defaultProxyId", "filterEnabled", "filterLocalNet",
        "filterLocals", "proxyEnabled", "scenarioId", "speedLimiterEnabled" };

    QStringList otherKeys = allKeys;
    for (const auto &key : groupsKeys) {
        ASSERT_TRUE(otherKeys.removeOne(key));
    }

    // Another flag edited
    conf.setFlagsEdited(FirewallConf::NoFlagGroups);
    ASSERT_TRUE(conf.flagsEdited());
    ASSERT_FALSE(conf.flagEdited(FirewallConf::FlagFilterMode));
    ASSERT_EQ(conf.flagsToSaveToVariant().toMap().keys(), otherKeys);

    // A group edited
    conf.setFlagsEdited(FirewallConf::FlagFilterEnabled);
    ASSERT_TRUE(conf.flagEdited(FirewallConf::FlagFilterEnabled));
    ASSERT_FALSE(conf.flagEdited(FirewallConf::FlagFilterMode));
    ASSERT_TRUE(conf.flagsToSaveToVariant().toMap().contains("filterEnabled"));
    ASSERT_FALSE(conf.flagsToSaveToVariant().toMap().contains("allowAllNew"));

    // All of them
    conf.setFlagsEdited(FirewallConf::AllFlagGroups);
    ASSERT_EQ(conf.flagsToSaveToVariant().toMap().keys(), allKeys);

    conf.resetEdited(FirewallConf::FlagsEdited);
    ASSERT_EQ(conf.flagsToSaveToVariant().toMap().keys(), allKeys);

    conf.resetEdited(FirewallConf::OptEdited);
    ASSERT_FALSE(conf.flagEdited(FirewallConf::FlagFilterMode));
}

TEST_F(ConfUtilTest, sameModeFlags)
{
    // The ini's flags edited by hand
    FirewallConf conf;
    conf.setAllowAllNew(true);
    conf.setAppBlockAll(false);
    conf.setAppAllowAll(true);
    conf.setBlockTraffic(true);
    conf.setBlockInetTraffic(true);
    const QVariant oldFlags = conf.flagsToVariant();

    // The same modes keep them as is
    conf.setFilterMode(FirewallConf::ModeAutoLearn);
    conf.setBlockTrafficIndex(FirewallConf::BlockTrafficAll);
    ASSERT_EQ(conf.flagsToVariant(), oldFlags);

    // The other ones
    conf.setFilterMode(FirewallConf::ModeBlockAll);
    conf.setBlockTrafficIndex(FirewallConf::BlockTrafficLan);
    ASSERT_TRUE(conf.appBlockAll());
    ASSERT_FALSE(conf.appAllowAll());
    ASSERT_FALSE(conf.allowAllNew());
    ASSERT_TRUE(conf.blockLanTraffic());
    ASSERT_FALSE(conf.blockTraffic());
    ASSERT_FALSE(conf.blockInetTraffic());
}

namespace {

// The window's copy: stale flags, the Filter Mode edited to Allow
void setupEditedFlagsConf(FirewallConf &conf)
{
    conf.setFilterMode(FirewallConf::ModeBlockAll);
    conf.setFilterEnabled(false);
    conf.setActivePeriodId(1);
    conf.setStealthMode(false);
    conf.resetEdited();

    conf.setFilterMode(FirewallConf::ModeAllowAll);
    conf.setFlagsEdited(FirewallConf::FlagFilterMode);
}

// The conf saved elsewhere meanwhile
void setupSavedFlagsConf(FirewallConf &conf)
{
    conf.setFilterMode(FirewallConf::ModeAutoLearn);
    conf.setFilterEnabled(true);
    conf.setActivePeriodId(2);
    conf.setStealthMode(true);
    conf.resetEdited();
}

}

TEST_F(ConfUtilTest, takeUneditedFlags)
{
    FirewallConf savedConf;
    setupSavedFlagsConf(savedConf);

    FirewallConf conf;
    setupEditedFlagsConf(conf);

    conf.takeUneditedFlags(savedConf);

    ASSERT_EQ(conf.filterMode(), FirewallConf::ModeAllowAll);
    ASSERT_TRUE(conf.filterEnabled());
    ASSERT_EQ(conf.activePeriodId(), 2);
    ASSERT_FALSE(conf.stealthMode()); // not a group: the edited conf's value

    ASSERT_TRUE(conf.flagEdited(FirewallConf::FlagFilterMode));
    ASSERT_FALSE(conf.flagEdited(FirewallConf::FlagFilterEnabled));

    // No flags edited: all are the saved ones
    FirewallConf optConf;
    setupEditedFlagsConf(optConf);
    optConf.resetEdited(FirewallConf::OptEdited);

    optConf.takeUneditedFlags(savedConf);

    ASSERT_EQ(optConf.filterMode(), FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(optConf.stealthMode());
}

TEST_F(ConfUtilTest, autoLearnSeconds)
{
    QTemporaryDir tempDir;
    const QString filePath = tempDir.filePath("test.ini");

    IniFileSettings settings(filePath);
    IniOptions ini(&settings);

    // The initial one: the default duration
    ASSERT_EQ(ini.initialAutoLearnSeconds(), DEFAULT_AUTO_LEARN_SECONDS);
    ASSERT_EQ(ini.autoLearnSeconds(), DEFAULT_AUTO_LEARN_SECONDS);
    ASSERT_TRUE(ini.isInitialAutoLearn());

    // Left
    ini.saveInitialAutoLearnSeconds(0);
    ASSERT_FALSE(ini.isInitialAutoLearn());
    ASSERT_EQ(ini.initialAutoLearnSeconds(), 0);
    ASSERT_EQ(ini.autoLearnSeconds(), 0);

    // Set by the user: of any Auto-Learn
    ini.setAutoLearnSeconds(120);
    ini.saveAndClear();
    ASSERT_EQ(ini.autoLearnSeconds(), 120);

    // Disabled by the user, the initial one too
    ini.setInitialAutoLearnSeconds(DEFAULT_AUTO_LEARN_SECONDS);
    ini.setAutoLearnSeconds(0);
    ini.saveAndClear();
    ASSERT_EQ(ini.autoLearnSeconds(), 0);
    ASSERT_FALSE(ini.isInitialAutoLearn());

    // Read from the file
    IniFileSettings fileSettings(filePath);
    IniOptions fileIni(&fileSettings);
    ASSERT_EQ(fileIni.initialAutoLearnSeconds(), DEFAULT_AUTO_LEARN_SECONDS);
    ASSERT_EQ(fileIni.autoLearnSeconds(), 0);
}

TEST_F(ConfUtilTest, autoLearnSecondsOldIni)
{
    QTemporaryDir tempDir;
    const QString filePath = tempDir.filePath("test.ini");

    // Not a new conf: no limit
    QSettings(filePath, QSettings::IniFormat).setValue("base/version", 0x032008);

    IniFileSettings settings(filePath);
    IniOptions ini(&settings);
    ASSERT_EQ(ini.initialAutoLearnSeconds(), 0);
    ASSERT_EQ(ini.autoLearnSeconds(), 0);

    // Kept when the ini gets the current version
    ini.saveAndClear();

    const QSettings fileIni(filePath, QSettings::IniFormat);
    ASSERT_NE(fileIni.value("base/version").toInt(), 0x032008);
    ASSERT_TRUE(fileIni.contains("conf/initialAutoLearnSeconds"));
}

TEST_F(ConfUtilTest, virusTotalMode)
{
    QTemporaryDir tempDir;

    IniFileSettings settings(tempDir.filePath("test.ini"));
    IniOptions ini(&settings);
    ASSERT_EQ(ini.virusTotalMode(), IniOptions::VirusTotalOff);

    ini.setVirusTotalMode(IniOptions::VirusTotalAutoAlert);
    ini.saveAndClear();
    ASSERT_EQ(ini.virusTotalMode(), IniOptions::VirusTotalAutoAlert);
}

TEST_F(ConfUtilTest, virusTotalApiKey)
{
    const QString apiKey = "0123456789abcdef";

    QTemporaryDir tempDir;
    const QString filePath = tempDir.filePath("test.ini");

    const auto savedText = [&] {
        return QSettings(filePath, QSettings::IniFormat).value("virusTotal/apiKey").toString();
    };

    {
        IniFileSettings settings(filePath);
        IniOptions ini(&settings);
        ASSERT_TRUE(ini.virusTotalApiKey().isEmpty());

        ASSERT_TRUE(ini.setVirusTotalApiKey(apiKey));
        ini.saveAndClear();
        ASSERT_EQ(ini.virusTotalApiKey(), apiKey);
    }

    const QString text = savedText();
    ASSERT_FALSE(text.isEmpty());
    ASSERT_FALSE(text.contains(apiKey));
    ASSERT_FALSE(QByteArray::fromBase64(text.toLatin1()).contains(apiKey.toLatin1()));

    // Read from the file
    IniFileSettings settings(filePath);
    IniOptions ini(&settings);
    ASSERT_EQ(ini.virusTotalApiKey(), apiKey);

    // The same key isn't encrypted again
    ASSERT_TRUE(ini.setVirusTotalApiKey(apiKey));
    ASSERT_TRUE(ini.map().isEmpty());

    // Encrypted by another machine
    ini.setValue("virusTotal/apiKey", "bm90IGVuY3J5cHRlZA==");
    ASSERT_TRUE(ini.virusTotalApiKey().isEmpty());

    // Removed
    ASSERT_TRUE(ini.setVirusTotalApiKey(apiKey));
    ASSERT_TRUE(ini.setVirusTotalApiKey({}));
    ini.saveAndClear();
    ASSERT_TRUE(ini.virusTotalApiKey().isEmpty());
    ASSERT_TRUE(savedText().isEmpty());
}

TEST_F(ConfUtilTest, setupWizardShown)
{
    QTemporaryDir tempDir;

    // A new conf
    {
        IniFileSettings settings(tempDir.filePath("new.ini"));
        const IniOptions ini(&settings);
        ASSERT_FALSE(ini.setupWizardShown());
    }

    // The previous version's conf
    const QString filePath = tempDir.filePath("old.ini");

    QSettings(filePath, QSettings::IniFormat).setValue("base/version", 0x032203);

    IniFileSettings settings(filePath);
    IniOptions ini(&settings);
    ASSERT_TRUE(ini.setupWizardShown());

    // Kept when the ini gets the current version
    ini.saveAndClear();

    const QSettings fileIni(filePath, QSettings::IniFormat);
    ASSERT_NE(fileIni.value("base/version").toInt(), 0x032203);
    ASSERT_TRUE(fileIni.value("conf/setupWizardShown").toBool());
}

TEST_F(ConfUtilTest, editedFlagsFromVariant)
{
    FirewallConf conf;
    setupEditedFlagsConf(conf);

    FirewallConf savedConf;
    setupSavedFlagsConf(savedConf);

    IniOptions ini;
    const QVariant confVar = conf.toVariant(ini, /*onlyEdited=*/true);

    savedConf.fromVariant(ini, confVar, /*onlyEdited=*/true);

    ASSERT_EQ(savedConf.filterMode(), FirewallConf::ModeAllowAll);
    ASSERT_TRUE(savedConf.filterEnabled());
    ASSERT_EQ(savedConf.activePeriodId(), 2);
    ASSERT_FALSE(savedConf.stealthMode());
    ASSERT_TRUE(savedConf.flagsEdited());

    // All the flags are sent to the clients
    ASSERT_TRUE(savedConf.flagEdited(FirewallConf::FlagFilterEnabled));
}

TEST_F(ConfUtilTest, appFiltersText)
{
    const QString filtersText = "IP(1.1.1.1):Act(Block)\n;\n"
                                "Port(80)\n;\n"
                                "# Terminating\n;\n"
                                "Act(Drop):Opt(Alert)";

    Rule rule;
    ConfUtil::parseAppFiltersText(filtersText, rule);

    ASSERT_EQ(rule.ruleText, "IP(1.1.1.1):Act(Block)\n;\nPort(80)");
    ASSERT_TRUE(rule.terminate);
    ASSERT_TRUE(rule.terminateBlocked);
    ASSERT_TRUE(rule.terminateDrop);
    ASSERT_TRUE(rule.terminateAlert);

    ASSERT_EQ(ConfUtil::appFiltersText(rule), filtersText);

    // Only the Terminating Rule
    rule = {};
    ConfUtil::parseAppFiltersText("# Terminating\n;\nAct(Allow)", rule);

    ASSERT_TRUE(rule.ruleText.isEmpty());
    ASSERT_TRUE(rule.terminate);
    ASSERT_FALSE(rule.terminateBlocked);
    ASSERT_FALSE(rule.terminateAlert);

    ASSERT_EQ(ConfUtil::appFiltersText(rule), "# Terminating\n;\nAct(Allow)");

    // The asking Terminating Rule
    rule = {};
    ConfUtil::parseAppFiltersText("# Terminating\n;\nAct(Ask)", rule);

    ASSERT_TRUE(rule.terminate);
    ASSERT_TRUE(rule.terminateBlocked);
    ASSERT_TRUE(rule.terminateAsk);
    ASSERT_FALSE(rule.terminateDrop);

    ASSERT_EQ(ConfUtil::appFiltersText(rule), "# Terminating\n;\nAct(Ask)");

    // No Terminating Rule
    rule = {};
    ConfUtil::parseAppFiltersText("Port(80)", rule);

    ASSERT_EQ(rule.ruleText, "Port(80)");
    ASSERT_FALSE(rule.terminate);

    ASSERT_EQ(ConfUtil::appFiltersText(rule), "Port(80)");

    // A filter of several lines
    const QString linesText = "Host(\n# CDN\na.com\n):Act(Allow)\n;\nPort(80)";

    rule = {};
    ConfUtil::parseAppFiltersText(linesText, rule);

    ASSERT_EQ(rule.ruleText, linesText);
    ASSERT_EQ(ConfUtil::splitAppFilters(rule.ruleText),
            QStringList({ "Host(\n# CDN\na.com\n):Act(Allow)", "Port(80)" }));
    ASSERT_TRUE(ConfBuffer().validateRuleText(rule.ruleText));

    ASSERT_EQ(ConfUtil::appFiltersText(rule), linesText);

    ASSERT_TRUE(ConfUtil::hasAppFiltersSeparator("Host(\n;\n)"));
    ASSERT_FALSE(ConfUtil::hasAppFiltersSeparator("Host(\n# a; b\n)"));
}

TEST_F(ConfUtilTest, appFiltersValid)
{
    App app;
    app.appPath = "C:\\App\\filters.exe";
    app.filtersText = "IP(1.1.1.1):Act(Block)\n;\n# Terminating\n;\nAct(Block)";

    ConfBuffer confBuf;
    ASSERT_TRUE(confBuf.writeAppEntry(app));

    const QByteArray buf = confBuf.buffer();

    const auto appEntryValid = [](const QByteArray &buf) {
        return DriverCommon::confAppEntryValid(buf.data(), quint32(buf.size()));
    };

    const auto appEntry = [](QByteArray &buf) { return PFORT_APP_ENTRY(buf.data()); };

    ASSERT_TRUE(appEntryValid(buf));
    ASSERT_EQ(quint32(buf.size()), fort_conf_app_entry_size(PCFORT_APP_ENTRY(buf.data())));

    PCFORT_CONF_RULE rule = fort_conf_app_entry_rule(PCFORT_APP_ENTRY(buf.data()));
    ASSERT_NE(rule, nullptr);
    ASSERT_TRUE(rule->has_filters);
    ASSERT_TRUE(rule->terminate);

    // Truncated
    ASSERT_FALSE(appEntryValid(buf.left(buf.size() - 2)));

    // Invalid rule's size
    {
        QByteArray badBuf = buf;
        appEntry(badBuf)->rule_size -= 2;

        ASSERT_FALSE(appEntryValid(badBuf));

        // Less than the rule's header
        appEntry(badBuf)->rule_size = 2;

        ASSERT_FALSE(appEntryValid(badBuf));
    }

    // The rule's set
    {
        QByteArray badBuf = buf;
        PFORT_CONF_RULE badRule = PFORT_CONF_RULE(fort_conf_app_entry_rule(appEntry(badBuf)));
        badRule->set_count = 1;

        ASSERT_FALSE(appEntryValid(badBuf));
    }

    // No filters
    app.filtersText = "# Terminating";

    ConfBuffer noFiltersBuf;
    ASSERT_TRUE(noFiltersBuf.writeAppEntry(app));
    ASSERT_EQ(PCFORT_APP_ENTRY(noFiltersBuf.data())->rule_size, 0u);
    ASSERT_TRUE(appEntryValid(noFiltersBuf.buffer()));

    // Odd path's length
    {
        QByteArray badBuf = noFiltersBuf.buffer();
        badBuf.append('\0');
        appEntry(badBuf)->path_len += 1;

        ASSERT_FALSE(appEntryValid(badBuf));
    }
}

TEST_F(ConfUtilTest, zonesValid)
{
    constexpr quint32 zone1 = (1 << 0);
    constexpr quint32 zone2 = (1 << 1);

    const QByteArray zone1Data = writeTestZone("10.0.0.0/8\n::1");
    const QByteArray zone2Data = writeTestZone("10.1.0.0/16");

    const QByteArray buf = writeTestZones(zone1 | zone2, { zone1Data, zone2Data });

    const auto zonesValid = [](const QByteArray &buf, quint32 len) {
        return DriverCommon::confZonesValid(buf.data(), len);
    };

    ASSERT_TRUE(zonesValid(buf, buf.size()));

    // Truncated
    ASSERT_FALSE(zonesValid(buf, buf.size() - 4));

    // Invalid zone's offset
    {
        QByteArray badBuf = buf;
        PFORT_CONF_ZONES zones = PFORT_CONF_ZONES(badBuf.data());
        zones->addr_off[1] = badBuf.size();

        ASSERT_FALSE(zonesValid(badBuf, badBuf.size()));
    }

    // Too many addresses
    {
        QByteArray badBuf = buf;
        PFORT_CONF_ZONES zones = PFORT_CONF_ZONES(badBuf.data());
        PFORT_CONF_ADDR_LIST addr_list = PFORT_CONF_ADDR_LIST(zones->data + zones->addr_off[0]);
        addr_list->ip_n = FORT_CONF_IP_MAX + 1;

        ASSERT_FALSE(zonesValid(badBuf, badBuf.size()));
    }

    // Migrated zone's data without IPv6 addresses
    {
        PCFORT_CONF_ADDR_LIST addr_list = PCFORT_CONF_ADDR_LIST(zone2Data.data());
        const QByteArray oldZone2Data =
                zone2Data.left(FORT_CONF_ADDR4_LIST_SIZE(addr_list->ip_n, addr_list->pair_n));

        const QByteArray migratedBuf = writeTestZones(zone1 | zone2, { zone1Data, oldZone2Data });

        ASSERT_TRUE(zonesValid(migratedBuf, migratedBuf.size()));
    }
}

TEST_F(ConfUtilTest, rulesValid)
{
    // Nested lists of the max depth
    QString nestedText = "1.1.1.1:port(80)\n2.2.2.2";
    for (int i = 0; i < FORT_CONF_RULE_FILTER_DEPTH_MAX; ++i) {
        nestedText = QString("{ %1 }:port(80)\n3.3.3.%2").arg(nestedText).arg(i + 1);
    }

    const QList<Rule> rules = {
        { .ruleId = 1, .ruleText = "1.1.1.1:80\ntcp(80-90)\nudp(53)\ndir(in):area(lan)" },
        { .blocked = true, .ruleId = 3, .ruleText = nestedText },
        { .ruleId = 4, .zones = { .accept_mask = 1 } },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/4));

    const auto rulesValid = [](const QByteArray &buf, quint32 len) {
        return DriverCommon::confRulesValid(buf.data(), len);
    };

    const auto ruleRef = [](QByteArray &buf, quint16 ruleId) {
        PFORT_CONF_RULES rules = PFORT_CONF_RULES(buf.data());
        const quint32 *rule_offsets = (const quint32 *) rules->data - 1;

        return PFORT_CONF_RULE(rules->data + rule_offsets[ruleId]);
    };

    const auto ruleFilterRef = [&](QByteArray &buf, quint16 ruleId) {
        PFORT_CONF_RULE rule = ruleRef(buf, ruleId);

        return PFORT_CONF_RULE_FILTER((char *) rule + FORT_CONF_RULE_SIZE(rule));
    };

    ASSERT_TRUE(rulesValid(buf, buf.size()));

    // Absent rule
    {
        FORT_CONF_META_CONN conn = {
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/2));
    }

    // Nested lists
    {
        FORT_CONF_META_CONN conn = {
            .ip_proto = IpProto_TCP,
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_TRUE(DriverCommon::confRulesConnBlocked(buf.data(), &conn, /*ruleId=*/3));
    }

    // Truncated
    ASSERT_FALSE(rulesValid(buf, buf.size() - 4));

    // Too many rules
    {
        // Absent rules by zero offsets
        QByteArray absentBuf(
                FORT_CONF_RULES_DATA_OFF + FORT_CONF_RULES_OFFSETS_SIZE(FORT_CONF_RULE_ID_MAX + 1),
                '\0');
        PFORT_CONF_RULES rules = PFORT_CONF_RULES(absentBuf.data());

        rules->max_rule_id = FORT_CONF_RULE_ID_MAX;
        ASSERT_TRUE(rulesValid(absentBuf, absentBuf.size()));

        rules->max_rule_id = FORT_CONF_RULE_ID_MAX + 1;
        ASSERT_FALSE(rulesValid(absentBuf, absentBuf.size()));
    }

    // Overlapped rules
    {
        QByteArray badBuf = buf;
        PFORT_CONF_RULES rules = PFORT_CONF_RULES(badBuf.data());
        quint32 *rule_offsets = (quint32 *) rules->data - 1;
        rule_offsets[3] = rule_offsets[1];

        ASSERT_FALSE(rulesValid(badBuf, badBuf.size()));
    }

    // Rule's offset in the rules' offsets
    {
        QByteArray badBuf = buf;
        PFORT_CONF_RULES rules = PFORT_CONF_RULES(badBuf.data());
        quint32 *rule_offsets = (quint32 *) rules->data - 1;
        rule_offsets[1] = 1;

        ASSERT_FALSE(rulesValid(badBuf, badBuf.size()));
    }

    // Zero filter's size
    {
        QByteArray badBuf = buf;
        ruleFilterRef(badBuf, 1)->size = 0;

        ASSERT_FALSE(rulesValid(badBuf, badBuf.size()));
    }

    // Too big filter's size
    {
        QByteArray badBuf = buf;
        ruleFilterRef(badBuf, 3)->size += 4;

        ASSERT_FALSE(rulesValid(badBuf, badBuf.size()));
    }

    // Invalid list's filter
    {
        QByteArray badBuf = buf;
        PFORT_CONF_RULE_FILTER rule_filter = ruleFilterRef(badBuf, 1);
        ASSERT_EQ(rule_filter->type, FORT_RULE_FILTER_TYPE_LIST_OR);

        PFORT_CONF_RULE_FILTER sub_filter = rule_filter + 1;
        sub_filter->size = rule_filter->size;

        ASSERT_FALSE(rulesValid(badBuf, badBuf.size()));
    }
}

TEST_F(ConfUtilTest, rulesCountryFilter)
{
    ConfBuffer confBuf;

    ASSERT_TRUE(confBuf.writeRules(TestRulesWalker(
            { { .ruleId = 1, .ruleText = "1.1.1.1:{ tcp(80)\ncountry(FR) }" } }, 1)));
    ASSERT_TRUE(DriverCommon::confRulesValid(confBuf.buffer().data(), confBuf.buffer().size()));

    // Lower case codes
    ASSERT_TRUE(confBuf.writeRules(
            TestRulesWalker({ { .ruleId = 1, .ruleText = "country(fr, Kz)" } }, 1)));

    // Bad codes
    for (const char *text : { "country(RUS)", "country(R)", "country(R1)" }) {
        ASSERT_FALSE(confBuf.writeRules(TestRulesWalker({ { .ruleId = 1, .ruleText = text } }, 1)))
                << text;
    }
}

TEST_F(ConfUtilTest, rulesPathFilter)
{
    ConfBuffer confBuf;

    // The odd sized protocol list is padded before the path filter
    ASSERT_TRUE(confBuf.writeRules(TestRulesWalker(
            { { .ruleId = 1,
                    .ruleText = "1.1.1.1:{ tcp(22)\nproto(6)\npath(**\\ssh.exe, /Tools/**, "
                                "/App/Exact.exe, /App/*.exe) }" } },
            1)));

    const QByteArray &buf = confBuf.buffer();
    ASSERT_TRUE(DriverCommon::confRulesValid(buf.data(), buf.size()));

    // The paths normalized as the Programs' ones, with their headers and terminating zeros
    const auto entryData = [](const QString &path, quint16 type) {
        const quint16 header = quint16(path.size() | (type << 14));

        return QByteArray((const char *) &header, sizeof(header))
                + QByteArray((const char *) path.utf16(), (path.size() + 1) * sizeof(wchar_t));
    };

    const QByteArray prefixData = entryData("\\tools\\", FORT_RULE_FILTER_PATH_TYPE_PREFIX);

    const QByteArray entries[] = {
        entryData("**\\ssh.exe", FORT_RULE_FILTER_PATH_TYPE_WILD),
        prefixData,
        entryData("\\app\\exact.exe", FORT_RULE_FILTER_PATH_TYPE_EXACT),
        entryData("\\app\\*.exe", FORT_RULE_FILTER_PATH_TYPE_WILD),
    };

    for (const QByteArray &data : entries) {
        const int pos = buf.indexOf(data);
        ASSERT_GT(pos, 0) << data.toHex().constData();
        ASSERT_EQ(pos % FORT_CONF_RULE_FILTER_ALIGN, 0) << data.toHex().constData();
    }

    const int prefixPos = buf.indexOf(prefixData);

    // Without the terminating zero
    {
        QByteArray badBuf = buf;
        badBuf[prefixPos + prefixData.size() - 2] = 'x';

        ASSERT_FALSE(DriverCommon::confRulesValid(badBuf.data(), badBuf.size()));
    }

    // An unknown type
    {
        QByteArray badBuf = buf;
        badBuf[prefixPos + 1] = char(badBuf[prefixPos + 1] | 0xC0);

        ASSERT_FALSE(DriverCommon::confRulesValid(badBuf.data(), badBuf.size()));
    }
}

TEST_F(ConfUtilTest, rulesPathFilterQuoted)
{
    const char *ruleText = "path(\"C:\\Program Files (x86)\\App\\*.exe\", **\\ssh.exe):tcp(22)";

    ASSERT_TRUE(ConfBuffer().validateRuleText(ruleText));

    ConfBuffer confBuf;
    ASSERT_TRUE(confBuf.writeRules(TestRulesWalker({ { .ruleId = 1, .ruleText = ruleText } }, 1)));

    const QByteArray &buf = confBuf.buffer();
    ASSERT_TRUE(DriverCommon::confRulesValid(buf.data(), buf.size()));

    // The pattern without the quotes, normalized as the Programs' paths
    const QString pattern = "C:\\program files (x86)\\app\\*.exe";
    const QByteArray patternData((const char *) pattern.utf16(), pattern.size() * sizeof(wchar_t));

    ASSERT_GT(buf.indexOf(patternData), 0);

    // Bad quoted values
    for (const char *text : { "path(\"C:\\App\\a.exe)", "path(\"\")", "path(C:\\App\\a.exe)" }) {
        ConfBuffer badConfBuf;

        ASSERT_FALSE(badConfBuf.validateRuleText(text)) << text;
    }
}

TEST_F(ConfUtilTest, ruleTextErrorPlace)
{
    const struct
    {
        const char *text;
        const char *message;
    } tests[] = {
        // A value per line
        { "tcp(80,\n443,\n99999)", "Line 3, column 1: Bad Port (Port='99999' line='99999')" },
        // Several values per line
        { "tcp(80, 81,\n443, 444,\n  500, 99999, 501)",
                "Line 3, column 8: Bad Port (Port='99999' line='99999')" },
        // The filters' lines
        { "tcp(80)\nudp(53)\n1.1.1.1:tcp(1, x)", "Line 3, column 16: Bad Port (" },
        // The empty lines before the filters
        { "\n\n tcp(99999)", "Line 3, column 6: Bad Port (" },
        // The parser's error
        { "tcp(80)\n\nprto(tcp)", "Line 3, column 1: Bad filter name: prto" },
    };

    for (const auto &test : tests) {
        ConfBuffer confBuf;

        ASSERT_FALSE(confBuf.validateRuleText(test.text)) << test.text;
        ASSERT_TRUE(confBuf.errorMessage().startsWith(test.message))
                << test.text << '\n'
                << confBuf.errorMessage().toStdString();
    }
}

// The place is of the filter's first value
TEST_F(ConfUtilTest, ruleTextErrorTooManyValues)
{
    QStringList ports;
    for (int i = 0; i < FORT_CONF_PORT_MAX; ++i) {
        ports.append(QString::number(1 + i * 2)); // not joined into a range
    }

    ConfBuffer confBuf;

    ASSERT_FALSE(confBuf.validateRuleText("udp(53)\n1.1.1.1:tcp(" + ports.join(',') + ')'));
    ASSERT_EQ(confBuf.errorMessage(), "Line 2, column 13: Too many values");
    ASSERT_EQ(confBuf.ruleTextError().filterType, FORT_RULE_FILTER_TYPE_PORT_TCP);

    ports.removeLast();
    ASSERT_TRUE(confBuf.validateRuleText("tcp(" + ports.join(',') + ')'));
}

TEST_F(ConfUtilTest, ruleTextErrorBadValue)
{
    for (const char *name :
            { "act", "area", "country", "dir", "ip_ver", "opt", "profile", "zones" }) {
        const QString ruleText = QString("%1(foo)").arg(name);

        ConfBuffer confBuf;
        ASSERT_FALSE(confBuf.validateRuleText(ruleText)) << name;

        const int column = int(ruleText.indexOf("foo")) + 1;

        ASSERT_EQ(confBuf.errorMessage(),
                QString("Line 1, column %1: Bad value (line='foo')").arg(column))
                << name;
    }
}

TEST_F(ConfUtilTest, ruleSetsLoop)
{
    const QList<Rule> rules = {
        { .ruleId = 1 },
        { .ruleId = 2 },
    };

    TestRulesWalker testRules(rules, /*maxRuleId=*/2);
    testRules.addRuleSet(1, { 2 });
    testRules.addRuleSet(2, { 1 });

    const QByteArray buf = writeTestRules(testRules);

    ASSERT_TRUE(DriverCommon::confRulesValid(buf.data(), buf.size()));

    FORT_CONF_META_CONN conn = {};

    ASSERT_FALSE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1));
}

TEST_F(ConfUtilTest, ruleZonesOwnInline)
{
    // Zones: 1 - "10.0.0.0/8", 2 - "10.1.0.0/16"
    constexpr quint32 zone1 = (1 << 0);
    constexpr quint32 zone2 = (1 << 1);

    const QList<Rule> rules = {
        { .ruleId = 1 },
        {
                .blocked = true,
                .inlineZones = true,
                .ruleId = 2,
                .zones = { .accept_mask = zone1, .reject_mask = zone2 },
                .ruleText = "zones(REJECTED)",
        },
        { .blocked = true, .ruleId = 3, .ruleText = "zones()" },
    };

    TestRulesWalker testRules(rules, /*maxRuleId=*/3);
    testRules.addRuleSet(1, { 2, 3 });

    const QByteArray buf = writeTestRules(testRules);

    const QByteArray zonesBuf = writeTestZones(
            zone1 | zone2, { writeTestZone("10.0.0.0/8"), writeTestZone("10.1.0.0/16") });

    FORT_CONF_META_CONN conn = {
        .remote_ip = { .v4 = NetFormatUtil::textToIp4("10.2.2.2") },
    };

    // The rule 3 without inline zones doesn't see the rule 2's inline zones
    ASSERT_FALSE(
            DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1, zonesBuf.data()));
}

TEST_F(ConfUtilTest, ruleFilterListNot)
{
    const QList<Rule> rules = {
        { .blocked = true, .ruleId = 1, .ruleText = "!{ 1.1.1.1\n2.2.2.2 }" },
        { .blocked = true, .ruleId = 2, .ruleText = "!{ 1.1.1.1 }" },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2));

    const auto connBlocked = [&](quint16 ruleId, const char *ip) {
        FORT_CONF_META_CONN conn = {
            .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
        };

        return DriverCommon::confRulesConnBlocked(buf.data(), &conn, ruleId);
    };

    // Negated list
    ASSERT_FALSE(connBlocked(/*ruleId=*/1, "1.1.1.1"));
    ASSERT_FALSE(connBlocked(/*ruleId=*/1, "2.2.2.2"));
    ASSERT_TRUE(connBlocked(/*ruleId=*/1, "3.3.3.3"));

    // Negated list of one filter
    ASSERT_FALSE(connBlocked(/*ruleId=*/2, "1.1.1.1"));
    ASSERT_TRUE(connBlocked(/*ruleId=*/2, "3.3.3.3"));
}

TEST_F(ConfUtilTest, ruleFilterListNotActionOption)
{
    const QList<Rule> rules = {
        { .blocked = false, .ruleId = 1, .ruleText = "port(80):!{ 1.1.1.1:act(BLOCK) }" },
        {
                .blocked = false,
                .logAllowedConn = false,
                .ruleId = 2,
                .ruleText = "port(80):!{ 1.1.1.1:opt(LOG) }",
        },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2));

    const auto connFiltered = [&](quint16 ruleId, const char *ip, FORT_CONF_META_CONN &conn) {
        conn = {
            .act = { .blocked = true },
            .remote_port = 80,
            .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
        };

        return DriverCommon::confRulesConnFiltered(buf.data(), &conn, ruleId);
    };

    FORT_CONF_META_CONN conn;

    // The negated list's matched action doesn't match the rule
    ASSERT_FALSE(connFiltered(/*ruleId=*/1, "1.1.1.1", conn));
    ASSERT_TRUE(conn.act.blocked);

    ASSERT_TRUE(connFiltered(/*ruleId=*/1, "2.2.2.2", conn));
    ASSERT_FALSE(conn.act.blocked);

    // The negated list's matched option doesn't match the rule
    ASSERT_FALSE(connFiltered(/*ruleId=*/2, "1.1.1.1", conn));
    ASSERT_FALSE(conn.act.conn_log);

    ASSERT_TRUE(connFiltered(/*ruleId=*/2, "2.2.2.2", conn));
    ASSERT_FALSE(conn.act.conn_log);
}

TEST_F(ConfUtilTest, ruleFilterEqualProtocolPorts)
{
    const QList<Rule> rules = {
        { .blocked = true, .ruleId = 1, .ruleText = "=tcp" },
        { .blocked = true, .ruleId = 2, .ruleText = "=tcp(21)" },
        { .blocked = true, .ruleId = 3, .ruleText = "=udp" },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/3));

    const auto connBlocked = [&](quint16 ruleId, quint8 ipProto, quint16 localPort,
                                     quint16 remotePort) {
        FORT_CONF_META_CONN conn = {
            .ip_proto = ipProto,
            .local_port = localPort,
            .remote_port = remotePort,
        };

        return DriverCommon::confRulesConnBlocked(buf.data(), &conn, ruleId);
    };

    // TCP with equal ports
    ASSERT_TRUE(connBlocked(/*ruleId=*/1, IpProto_TCP, 21, 21));
    ASSERT_FALSE(connBlocked(/*ruleId=*/1, IpProto_TCP, 50000, 80));
    ASSERT_FALSE(connBlocked(/*ruleId=*/1, IpProto_UDP, 53, 53));

    // TCP with the equal port 21
    ASSERT_TRUE(connBlocked(/*ruleId=*/2, IpProto_TCP, 21, 21));
    ASSERT_FALSE(connBlocked(/*ruleId=*/2, IpProto_TCP, 50000, 21));
    ASSERT_FALSE(connBlocked(/*ruleId=*/2, IpProto_UDP, 21, 21));

    // UDP with equal ports
    ASSERT_TRUE(connBlocked(/*ruleId=*/3, IpProto_UDP, 53, 53));
    ASSERT_FALSE(connBlocked(/*ruleId=*/3, IpProto_UDP, 50000, 53));
    ASSERT_FALSE(connBlocked(/*ruleId=*/3, IpProto_TCP, 53, 53));
}

TEST_F(ConfUtilTest, ruleSetKeepsParentOptions)
{
    const QList<Rule> rules = {
        {
                .blocked = false,
                .exclusive = true,
                .ruleId = 1,
                .ruleText = "dir(OUT):opt(ALERT, NOLOG)",
        },
        { .blocked = false, .ruleId = 2, .ruleText = "port(80)" },
    };

    TestRulesWalker testRules(rules, /*maxRuleId=*/2);
    testRules.addRuleSet(1, { 2 });

    const QByteArray buf = writeTestRules(testRules);

    FORT_CONF_META_CONN conn = {
        .inbound = false,
        .act = { .blocked = true },
        .remote_port = 80,
    };

    ASSERT_TRUE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1));

    ASSERT_FALSE(conn.act.blocked);

    // The set's filtered rule keeps the parent's options
    ASSERT_TRUE(conn.act.conn_alert);
    ASSERT_TRUE(conn.act.conn_nolog);
}

TEST_F(ConfUtilTest, ruleExclusiveSetNotFiltered)
{
    const QList<Rule> rules = {
        {
                .blocked = false,
                .exclusive = true,
                .ruleId = 1,
                .ruleText = "dir(OUT)",
        },
        { .blocked = false, .ruleId = 2, .ruleText = "port(445)" },
    };

    TestRulesWalker testRules(rules, /*maxRuleId=*/2);
    testRules.addRuleSet(1, { 2 });

    const QByteArray buf = writeTestRules(testRules);

    FORT_CONF_META_CONN conn = {
        .inbound = false,
        .act = { .blocked = true },
        .remote_port = 80,
    };

    // The rule's filter is matched, but its set isn't
    ASSERT_FALSE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1));

    ASSERT_TRUE(conn.act.blocked);
}

TEST_F(ConfUtilTest, ruleFilterActionNotMatched)
{
    const QList<Rule> rules = {
        {
                .blocked = true,
                .ruleId = 1,
                .ruleText = "act(ALLOW):{ act(BLOCK):port(1) | port(80) }",
        },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/1));

    const auto connBlocked = [&](quint16 port) {
        FORT_CONF_META_CONN conn = {
            .remote_port = port,
        };

        return DriverCommon::confRulesConnBlocked(buf.data(), &conn, /*ruleId=*/1);
    };

    // The not matched list's line doesn't apply its action
    ASSERT_FALSE(connBlocked(80));

    // The block action wins
    ASSERT_TRUE(connBlocked(1));
}

TEST_F(ConfUtilTest, ruleFilterActionDrop)
{
    const QList<Rule> rules = {
        { .blocked = false, .ruleId = 1, .ruleText = "act(DROP):port(80)" },
        { .blocked = true, .ruleId = 2, .ruleText = "act(ALLOW):{ act(DROP):port(1) | port(80) }" },
    };

    const QByteArray buf = writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2));

    const auto connFiltered = [&](quint16 ruleId, quint16 port, FORT_CONF_META_CONN &conn) {
        conn = {
            .act = { .blocked = true },
            .remote_port = port,
        };

        return DriverCommon::confRulesConnFiltered(buf.data(), &conn, ruleId);
    };

    FORT_CONF_META_CONN conn;

    // Dropped
    ASSERT_TRUE(connFiltered(/*ruleId=*/1, 80, conn));
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_TRUE(conn.act.drop_blocked);

    // Not filtered
    ASSERT_FALSE(connFiltered(/*ruleId=*/1, 81, conn));
    ASSERT_FALSE(conn.act.drop_blocked);

    // The not matched list's line doesn't drop
    ASSERT_TRUE(connFiltered(/*ruleId=*/2, 80, conn));
    ASSERT_FALSE(conn.act.blocked);
    ASSERT_FALSE(conn.act.drop_blocked);

    // The drop action wins
    ASSERT_TRUE(connFiltered(/*ruleId=*/2, 1, conn));
    ASSERT_TRUE(conn.act.blocked);
    ASSERT_TRUE(conn.act.drop_blocked);
}

TEST_F(ConfUtilTest, ruleSetsNestedRuleId)
{
    const QList<Rule> rules = {
        { .ruleId = 1 },
        { .ruleId = 2 },
        { .blocked = true, .ruleId = 3, .ruleText = "port(80)" },
    };

    TestRulesWalker testRules(rules, /*maxRuleId=*/3);
    testRules.addRuleSet(1, { 2 });
    testRules.addRuleSet(2, { 3 });

    const QByteArray buf = writeTestRules(testRules);

    FORT_CONF_META_CONN conn = {
        .remote_port = 80,
    };

    ASSERT_TRUE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1));

    // The top filtered rule
    ASSERT_EQ(conn.rule_id, 1);

    // Its filtered sub-rules: down to the deepest
    ASSERT_EQ(conn.sub_rule_ids_count, 2);
    ASSERT_EQ(conn.sub_rule_ids[0], 2);
    ASSERT_EQ(conn.sub_rule_ids[1], 3);
}

TEST_F(ConfUtilTest, ruleSetsDeepestRuleId)
{
    // The deepest chain of Rules allowed by ConfRuleManager::checkRuleSetValid()
    constexpr quint16 rulesCount = FORT_CONF_RULE_SET_DEPTH_MAX + 1;

    QList<Rule> rules;
    for (quint16 ruleId = 1; ruleId < rulesCount; ++ruleId) {
        rules.append({ .ruleId = ruleId });
    }
    rules.append({ .blocked = true, .ruleId = rulesCount, .ruleText = "port(80)" });

    TestRulesWalker testRules(rules, /*maxRuleId=*/rulesCount);
    for (quint16 ruleId = 1; ruleId < rulesCount; ++ruleId) {
        testRules.addRuleSet(ruleId, { quint16(ruleId + 1) });
    }

    const QByteArray buf = writeTestRules(testRules);

    FORT_CONF_META_CONN conn = {
        .remote_port = 80,
    };

    ASSERT_TRUE(DriverCommon::confRulesConnFiltered(buf.data(), &conn, /*ruleId=*/1));
    ASSERT_EQ(conn.rule_id, 1);

    // All the sub-rules are kept
    ASSERT_EQ(conn.sub_rule_ids_count, rulesCount - 1);
    ASSERT_EQ(conn.sub_rule_ids[0], 2);
    ASSERT_EQ(conn.sub_rule_ids[rulesCount - 2], rulesCount);
}

TEST_F(ConfUtilTest, defaultPresetRules)
{
    Q_INIT_RESOURCE(conf_rule);

    const auto presetsFile = PresetRulesManager::loadPresetsFile();

    // Compared as a string: YYYYMMDDNN
    const QRegularExpression versionRe("^\\d{10}$");

    const auto version = presetsFile.value("version").toString();
    ASSERT_TRUE(versionRe.match(version).hasMatch()) << qPrintable(version);

    const auto presets = presetsFile.value("rules").toList();
    ASSERT_FALSE(presets.isEmpty());

    QStringList codes;
    for (const auto &presetVar : presets) {
        const auto preset = presetVar.toMap();
        const auto code = preset.value("code").toString();
        ASSERT_FALSE(code.isEmpty());
        ASSERT_FALSE(codes.contains(code)) << qPrintable(code);
        ASSERT_FALSE(preset.value("name").toString().isEmpty()) << qPrintable(code);

        // The version adding it
        const auto since = preset.value("since").toString();
        ASSERT_TRUE(versionRe.match(since).hasMatch())
                << qPrintable(code) << ": " << qPrintable(since);
        ASSERT_LE(since, version) << qPrintable(code);

        ConfBuffer confBuf;
        ASSERT_TRUE(confBuf.validateRuleText(preset.value("text").toStringList().join('\n')))
                << qPrintable(code) << ": " << qPrintable(confBuf.errorMessage());

        // The presets are added before
        const auto presetCodes = preset.value("presets").toStringList();
        for (const auto &presetCode : presetCodes) {
            ASSERT_TRUE(codes.contains(presetCode)) << qPrintable(presetCode);
        }

        codes.append(code);
    }
}

namespace {

// 1.1.1.1 is added to the name example.com
BOOL testHostIpIncluded(
        void * /*ctx*/, PCFORT_CONF_META_CONN conn, PCFORT_CONF_RULE_FILTER_HOST host)
{
    return conn->remote_ip.v4 == NetFormatUtil::textToIp4("1.1.1.1")
            && fort_conf_host_name_included(host, HostRange::nameId(u"example.com"));
}

bool hostConnBlocked(const QByteArray &rulesBuf, quint16 ruleId, const char *ip)
{
    FORT_CONF_META_CONN conn = {
        .ip_proto = IpProto_TCP,
        .remote_port = 443,
        .remote_ip = { .v4 = NetFormatUtil::textToIp4(ip) },
        .host_ip_included = testHostIpIncluded,
    };

    return DriverCommon::confRulesConnBlocked(rulesBuf.data(), &conn, ruleId);
}

}

TEST_F(ConfUtilTest, ruleFilterHost)
{
    const QList<Rule> rules = {
        { .blocked = true, .ruleId = 1, .ruleText = "host(example.com, *.Example.org)" },
        { .blocked = true, .ruleId = 2, .ruleText = "!host(*.example.org, example.com.):tcp(443)" },
        { .blocked = true, .ruleId = 3, .ruleText = "host(example.net)" },
    };

    const TestRulesWalker testRules(rules, /*maxRuleId=*/3);

    HostRefs hostRefs;

    const QByteArray buf = writeTestRules(testRules, &hostRefs);

    // The same names are of one host() filter
    ASSERT_TRUE(hostRefs.isChanged());
    ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "*.example.org,example.com", "example.net" }));

    ASSERT_TRUE(hostConnBlocked(buf, /*ruleId=*/1, "1.1.1.1"));
    ASSERT_FALSE(hostConnBlocked(buf, /*ruleId=*/1, "2.2.2.2"));

    ASSERT_FALSE(hostConnBlocked(buf, /*ruleId=*/2, "1.1.1.1"));
    ASSERT_TRUE(hostConnBlocked(buf, /*ruleId=*/2, "2.2.2.2"));

    ASSERT_FALSE(hostConnBlocked(buf, /*ruleId=*/3, "1.1.1.1"));

    // Without the IPs
    {
        FORT_CONF_META_CONN conn = {
            .remote_ip = { .v4 = NetFormatUtil::textToIp4("1.1.1.1") },
        };

        ASSERT_FALSE(DriverCommon::confRulesConnBlocked(buf.data(), &conn, /*ruleId=*/1));
    }
}

TEST_F(ConfUtilTest, ruleFilterHostNameIds)
{
    QList<Rule> rules = {
        { .blocked = true, .ruleId = 1, .ruleText = "host(example.com)" },
    };

    const auto writeRules = [&](HostRefs &hostRefs) {
        return writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/1), &hostRefs);
    };

    HostRefs hostRefs;

    ASSERT_TRUE(hostConnBlocked(writeRules(hostRefs), /*ruleId=*/1, "1.1.1.1"));

    const quint32 addedNamesCount = hostRefs.addedNamesCount();

    // The filter's name added: its other name keeps the IPs
    {
        rules[0].ruleText = "host(example.com, example.io)";

        ASSERT_TRUE(hostConnBlocked(writeRules(hostRefs), /*ruleId=*/1, "1.1.1.1"));
        ASSERT_EQ(hostRefs.addedNamesCount(), addedNamesCount + 1);
    }

    // The filter's name removed
    {
        hostRefs.resetChanged();

        rules[0].ruleText = "host(example.com)";

        ASSERT_TRUE(hostConnBlocked(writeRules(hostRefs), /*ruleId=*/1, "1.1.1.1"));
        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.addedNamesCount(), addedNamesCount + 1);
    }

    // The same filters
    {
        hostRefs.resetChanged();

        writeRules(hostRefs);

        ASSERT_FALSE(hostRefs.isChanged());
    }

    // The new references have the same ids: after the service's restart
    {
        HostRefs newHostRefs;

        ASSERT_TRUE(hostConnBlocked(writeRules(newHostRefs), /*ruleId=*/1, "1.1.1.1"));
    }
}

TEST_F(ConfUtilTest, hostRefsMatcher)
{
    const QList<Rule> rules = {
        { .ruleId = 1, .ruleText = "host(example.com, *.example.org)" },
        { .ruleId = 2, .ruleText = "host(example.net)" },
    };

    HostRefs hostRefs;

    writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2), &hostRefs);

    const HostMatcher hostMatcher = hostRefs.hostMatcher();

    ASSERT_EQ(hostMatcher.match(u"example.com").nameIds,
            QVector<quint64>({ HostRange::nameId(u"example.com") }));
    ASSERT_EQ(hostMatcher.match(u"www.example.org").nameIds,
            QVector<quint64>({ HostRange::nameId(u"*.example.org") }));
    ASSERT_EQ(hostMatcher.match(u"example.net").nameIds,
            QVector<quint64>({ HostRange::nameId(u"example.net") }));
    ASSERT_TRUE(hostMatcher.match(u"example.org").isEmpty());
}

TEST_F(ConfUtilTest, hostRefsSources)
{
    HostRange rulesRange;
    ASSERT_TRUE(rulesRange.fromText("example.com"));

    HostRange appsRange;
    ASSERT_TRUE(appsRange.fromText("example.org"));

    HostRefs hostRefs;

    hostRefs.beginSource(HostRefs::SourceConf);
    hostRefs.addHostFilter(appsRange);
    hostRefs.endSource(/*ok=*/true);

    // The Rules keep the Programs' filters
    hostRefs.beginSource(HostRefs::SourceRules);
    hostRefs.addHostFilter(rulesRange);
    hostRefs.endSource(/*ok=*/true);

    ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.org", "example.com" }));

    // The failed write of the Rules keeps their filters: the driver keeps the Rules
    hostRefs.beginSource(HostRefs::SourceRules);
    hostRefs.endSource(/*ok=*/false);

    hostRefs.beginSource(HostRefs::SourceConf);
    hostRefs.addHostFilter(appsRange);
    hostRefs.endSource(/*ok=*/true);

    ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.org", "example.com" }));

    // The Programs without host() filters
    hostRefs.beginSource(HostRefs::SourceConf);
    hostRefs.endSource(/*ok=*/true);

    ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.com" }));
}

namespace {

void writeTestConf(const FirewallConf &conf, const TestApps &testApps, HostRefs *hostRefs)
{
    EnvManager envManager;

    ConfBuffer confBuf;
    confBuf.setHostRefs(hostRefs);

    if (!confBuf.writeConf(conf, &testApps, &envManager)) {
        qCritical() << "Error:" << confBuf.errorMessage();
        Q_UNREACHABLE();
    }
}

App exeApp(const QString &appPath, const FORT_CONF_RULE_ZONES &zones)
{
    App app;
    app.appPath = appPath;
    app.zones = zones;
    return app;
}

bool writeTestApp(const App &app, HostRefs *hostRefs)
{
    ConfBuffer appBuf;
    appBuf.setHostRefs(hostRefs);

    return appBuf.writeAppEntry(app);
}

App hostApp(const QString &appPath, const QString &hostNames)
{
    App app;
    app.appPath = appPath;
    app.filtersText = QString("Host(%1):Act(Block)").arg(hostNames);
    return app;
}

}

TEST_F(ConfUtilTest, hostRefsZonesAddressGroups)
{
    FirewallConf conf;

    conf.lanAddressGroup()->setExcludeZones(0x1);
    conf.inetAddressGroup()->setIncludeZones(0x2);
    conf.inetAddressGroup()->setExcludeZones(0x4);

    HostRefs hostRefs;

    writeTestConf(conf, TestApps(QList<App> {}), &hostRefs);

    ASSERT_TRUE(hostRefs.isChanged());
    ASSERT_EQ(hostRefs.zonesMask(), 0x7u);

    // The removed Zones aren't referenced
    {
        hostRefs.resetChanged();

        conf.inetAddressGroup()->setExcludeZones(0);
        writeTestConf(conf, TestApps(QList<App> {}), &hostRefs);

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.zonesMask(), 0x3u);
    }

    // The same Zones
    {
        hostRefs.resetChanged();

        writeTestConf(conf, TestApps(QList<App> {}), &hostRefs);

        ASSERT_FALSE(hostRefs.isChanged());
    }
}

TEST_F(ConfUtilTest, hostRefsZonesApps)
{
    FirewallConf conf;

    App wildApp = wildcardApp("C:\\A\\**");
    wildApp.zones = { .accept_mask = 0x1 };

    const TestApps testApps({
            wildApp,
            exeApp("C:\\B\\b.exe", { .reject_mask = 0x2 }),
    });

    HostRefs hostRefs;

    writeTestConf(conf, testApps, &hostRefs);

    ASSERT_TRUE(hostRefs.isChanged());
    ASSERT_EQ(hostRefs.zonesMask(), 0x3u);

    // A Program written alone adds its Zones
    {
        hostRefs.resetChanged();

        ASSERT_TRUE(writeTestApp(exeApp("C:\\C\\c.exe", { .accept_mask = 0x4 }), &hostRefs));

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.zonesMask(), 0x7u);
    }

    // A Program written alone replaces its Zones of the full write
    {
        hostRefs.resetChanged();

        ASSERT_TRUE(writeTestApp(exeApp("C:\\B\\b.exe", {}), &hostRefs));

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.zonesMask(), 0x5u);
    }

    // The full write forgets the Zones of the Programs it hasn't
    {
        hostRefs.resetChanged();

        writeTestConf(conf, testApps, &hostRefs);

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.zonesMask(), 0x3u);
    }
}

TEST_F(ConfUtilTest, hostRefsAppAlone)
{
    HostRefs hostRefs;

    ASSERT_TRUE(writeTestApp(hostApp("C:\\A\\a.exe", "example.com"), &hostRefs));
    ASSERT_TRUE(writeTestApp(hostApp("C:\\B\\b.exe", "example.com"), &hostRefs));

    ASSERT_TRUE(hostRefs.isChanged());
    ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.com" }));

    // The Program's filter replaced
    {
        hostRefs.resetChanged();

        ASSERT_TRUE(writeTestApp(hostApp("C:\\A\\a.exe", "example.net"), &hostRefs));

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.com", "example.net" }));
    }

    // The removed Programs
    {
        hostRefs.resetChanged();

        ASSERT_TRUE(writeTestApp(exeApp("C:\\B\\b.exe", {}), &hostRefs));

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.hostKeys(), QSet<QString>({ "example.net" }));

        ASSERT_TRUE(writeTestApp(exeApp("C:\\A\\a.exe", {}), &hostRefs));

        ASSERT_TRUE(hostRefs.hostKeys().isEmpty());
    }
}

TEST_F(ConfUtilTest, hostRefsZonesRules)
{
    QList<Rule> rules = {
        { .ruleId = 1, .zones = { .accept_mask = 0x1 } },
        { .ruleId = 2, .zones = { .reject_mask = 0x2 } },
    };

    HostRefs hostRefs;

    writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2), &hostRefs);

    ASSERT_TRUE(hostRefs.isChanged());
    ASSERT_EQ(hostRefs.zonesMask(), 0x3u);

    // The Rules keep the conf's Zones
    FirewallConf conf;
    conf.inetAddressGroup()->setExcludeZones(0x4);

    writeTestConf(conf, TestApps(QList<App> {}), &hostRefs);

    ASSERT_EQ(hostRefs.zonesMask(), 0x7u);

    // The Rules without Zones
    {
        hostRefs.resetChanged();

        rules[0].zones = {};
        rules[1].zones = {};
        writeTestRules(TestRulesWalker(rules, /*maxRuleId=*/2), &hostRefs);

        ASSERT_TRUE(hostRefs.isChanged());
        ASSERT_EQ(hostRefs.zonesMask(), 0x4u);
    }
}

TEST_F(ConfUtilTest, hostIpsWrite)
{
    const ip4_arr_t ip4Array = {
        NetFormatUtil::textToIp4("1.1.1.1"),
        NetFormatUtil::textToIp4("8.8.8.8"),
    };
    const ip6_arr_t ip6Array = { NetFormatUtil::textToIp6("2001:db8::1") };

    ConfBuffer confBuf;
    confBuf.writeHostIps({ .zonesMask = 0x5 }, 300, ip4Array, ip6Array);

    const QByteArray &buf = confBuf.buffer();
    const auto hostIps = PCFORT_CONF_HOST_IPS(buf.constData());

    ASSERT_TRUE(fort_conf_host_ips_valid(hostIps, buf.size()));
    ASSERT_FALSE(fort_conf_host_ips_valid(hostIps, buf.size() - 1));

    ASSERT_EQ(hostIps->ip4_n, 2);
    ASSERT_EQ(hostIps->ip6_n, 1);
    ASSERT_EQ(hostIps->zones_mask, 0x5);
    ASSERT_EQ(hostIps->ttl, 300);

    const char *data = hostIps->data;
    ASSERT_EQ(memcmp(data, ip4Array.constData(), 2 * sizeof(quint32)), 0);
    ASSERT_EQ(memcmp(data + 2 * sizeof(quint32), ip6Array.constData(), sizeof(ip6_addr_t)), 0);

    // Without Zones
    confBuf.writeHostIps({}, 300, ip4Array, {});
    ASSERT_FALSE(fort_conf_host_ips_valid(
            PCFORT_CONF_HOST_IPS(confBuf.buffer().constData()), confBuf.buffer().size()));

    // With the host() filters' names' ids only
    {
        const longlongs_arr_t nameIds = { 3, 5 };

        confBuf.writeHostIps({ .nameIds = nameIds }, 300, ip4Array, {});

        const QByteArray &hostsBuf = confBuf.buffer();
        const auto hostsIps = PCFORT_CONF_HOST_IPS(hostsBuf.constData());

        ASSERT_TRUE(fort_conf_host_ips_valid(hostsIps, hostsBuf.size()));

        ASSERT_EQ(hostsIps->name_n, 2);
        ASSERT_EQ(hostsIps->ip4_n, 2);
        ASSERT_EQ(hostsIps->zones_mask, 0);

        const char *hostsData = hostsIps->data;
        ASSERT_EQ(memcmp(hostsData, nameIds.constData(), 2 * sizeof(quint64)), 0);
        ASSERT_EQ(
                memcmp(hostsData + 2 * sizeof(quint64), ip4Array.constData(), 2 * sizeof(quint32)),
                0);
    }
}

TEST_F(ConfUtilTest, hostIpsWriteMax)
{
    const ip4_arr_t ip4Array = { NetFormatUtil::textToIp4("1.1.1.1") };

    longlongs_arr_t nameIds(FORT_CONF_HOST_IPS_MAX);
    std::iota(nameIds.begin(), nameIds.end(), 1);

    ConfBuffer confBuf;

    // Fills the table
    ASSERT_TRUE(confBuf.writeHostIps({ .nameIds = nameIds }, 300, ip4Array, {}));
    ASSERT_TRUE(fort_conf_host_ips_valid(
            PCFORT_CONF_HOST_IPS(confBuf.buffer().constData()), confBuf.buffer().size()));

    // The Zones' IP is one more
    ASSERT_FALSE(confBuf.writeHostIps({ .zonesMask = 0x1, .nameIds = nameIds }, 300, ip4Array, {}));

    // The names' count doesn't fit UINT16, even without IPs
    nameIds.append(FORT_CONF_HOST_IPS_MAX + 1);
    ASSERT_FALSE(confBuf.writeHostIps({ .nameIds = nameIds }, 300, {}, {}));

    // The driver rejects the IPs not fitting the table
    {
        constexpr int nameN = FORT_CONF_HOST_IPS_MAX / 2 + 1;
        constexpr int ip4N = 2;

        QByteArray buf(FORT_CONF_HOST_IPS_SIZE(nameN, ip4N, 0), '\x01');

        const auto hostIps = PFORT_CONF_HOST_IPS(buf.data());
        hostIps->name_n = nameN;
        hostIps->ip4_n = ip4N;
        hostIps->ip6_n = 0;
        hostIps->zones_mask = 0;

        ASSERT_FALSE(fort_conf_host_ips_valid(hostIps, buf.size()));

        hostIps->name_n = nameN - 1;
        ASSERT_TRUE(fort_conf_host_ips_valid(hostIps, buf.size() - int(sizeof(quint64))));
    }
}
