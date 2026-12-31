#pragma once

#include <QSignalSpy>

#include <googletest.h>
#include <mocks/mockappinfomanager.h>

#include <appinfo/appinfo.h>
#include <appinfo/appinfocache.h>
#include <appinfo/appinfomanager.h>
#include <appinfo/appinfoutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/iconcache.h>
#include <util/ioc/ioccontainer.h>

class AppInfoCacheTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void cacheInfo(const AppInfo &appInfo);

protected:
    const QString m_appPath = "C:\\test\\cached.exe";

    IocContainer m_ioc;

    NiceMock<MockAppInfoManager> m_appInfoManager;
    AppInfoCache m_appInfoCache;
};

void AppInfoCacheTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<AppInfoManager>(m_appInfoManager);

    m_appInfoCache.setUp();
}

void AppInfoCacheTest::TearDown()
{
    m_appInfoCache.tearDown();
}

void AppInfoCacheTest::cacheInfo(const AppInfo &appInfo)
{
    m_appInfoCache.appInfo(m_appPath);

    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/true);

    Mock::VerifyAndClearExpectations(&m_appInfoManager);
}

// The outdated signature is looked up by the explicit call only, once
TEST_F(AppInfoCacheTest, lookupSignInfo)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.signCheckTime = DateUtil::now().addDays(-1);

    cacheInfo(appInfo);

    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/true)).Times(1);

    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info));

    m_appInfoCache.lookupSignInfo(m_appPath);
    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info));
    ASSERT_EQ(int(info.signStatus), int(AppInfo::SignUnsigned));

    // A failed check is outdated at once, but isn't looked up again by itself
    appInfo.signStatus = AppInfo::SignError;
    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/true);

    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info));
    ASSERT_EQ(int(info.signStatus), int(AppInfo::SignError));
}

TEST_F(AppInfoCacheTest, lookupFreshSignInfo)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.signCheckTime = DateUtil::now();

    cacheInfo(appInfo);

    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(_, _)).Times(0);

    m_appInfoCache.lookupSignInfo(m_appPath);
    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info));
}

// The signature is looked up besides the running lookup without it, whose end isn't its one
TEST_F(AppInfoCacheTest, lookupSignInfoBesideInfoLookup)
{
    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/false)).Times(1);
    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info));
    ASSERT_FALSE(m_appInfoCache.appInfo(m_appPath).isSignLookedUp);
    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/true)).Times(1);
    m_appInfoCache.lookupSignInfo(m_appPath);

    AppInfo appInfo;
    appInfo.iconId = 1;

    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/false);

    // Still waited, not looked up again
    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info, /*withSign=*/true));
    ASSERT_FALSE(info.isSignChecked());
    ASSERT_TRUE(m_appInfoCache.appInfo(m_appPath).isSignLookedUp);

    appInfo.signStatus = AppInfo::SignValid;
    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/true);

    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info, /*withSign=*/true));
    ASSERT_TRUE(info.isSignValid());
    ASSERT_FALSE(m_appInfoCache.appInfo(m_appPath).isSignLookedUp);
}

// The System's info is looked up too, but it has no signature
TEST_F(AppInfoCacheTest, systemSignLookup)
{
    EXPECT_CALL(m_appInfoManager, lookupAppInfo(_, /*withSign=*/true)).WillOnce(Return(true));

    ASSERT_FALSE(m_appInfoCache.appInfo(FileUtil::systemApp(), /*withSign=*/true).isSignLookedUp);
}

// The lookup not sent to the Service isn't waited for
TEST_F(AppInfoCacheTest, failedSignLookup)
{
    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/true))
            .WillOnce(Return(false))
            .WillOnce(Return(true));

    m_appInfoCache.lookupSignInfo(m_appPath);
    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info));

    m_appInfoCache.lookupSignInfo(m_appPath);
    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info));
}

// The Service is connected again: the lost lookup is started anew by its waiting window
TEST_F(AppInfoCacheTest, lostSignLookup)
{
    QSignalSpy spy(&m_appInfoCache, &AppInfoCache::cacheChanged);

    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/true)).Times(2);

    m_appInfoCache.lookupSignInfo(m_appPath);

    emit m_appInfoManager.lookupsLost();
    ASSERT_TRUE(spy.wait());

    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info, /*withSign=*/true));

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/true);

    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(m_appPath, info, /*withSign=*/true));
    ASSERT_TRUE(info.isSignValid());
}

// The Service is connected by the lookup itself, which isn't lost
TEST_F(AppInfoCacheTest, reconnectBySignLookup)
{
    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/true)).WillOnce([&] {
        emit m_appInfoManager.lookupsLost();
        return true;
    });

    m_appInfoCache.lookupSignInfo(m_appPath);
    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(m_appPath, info));
}

// Not a verified signature only is looked up on cacheChanged, a failed check isn't repeated
TEST_F(AppInfoCacheTest, lookupMissedSignInfo)
{
    const QString appPath = "C:/Windows/System32/cmd.exe";

    bool fileExists = false;

    AppInfo appInfo;
    appInfo.iconId = 1;
    appInfo.fileModTime = AppInfoUtil::fileModTime(appPath, fileExists);
    ASSERT_TRUE(fileExists);

    m_appInfoCache.appInfo(appPath);
    emit m_appInfoManager.lookupInfoFinished(appPath, appInfo, /*withSign=*/false);
    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    AppInfo info;

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(appPath, /*withSign=*/true)).Times(1);

    // Not requested
    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(appPath, info));

    ASSERT_TRUE(m_appInfoCache.lookupAppInfo(appPath, info, /*withSign=*/true));

    appInfo.signStatus = AppInfo::SignError;
    emit m_appInfoManager.lookupInfoFinished(appPath, appInfo, /*withSign=*/true);

    ASSERT_FALSE(m_appInfoCache.lookupAppInfo(appPath, info, /*withSign=*/true));
}

// The shown icon isn't replaced by the default one, while the info's icon is loaded
TEST_F(AppInfoCacheTest, keptIcon)
{
    m_appInfoCache.appInfo(m_appPath);

    const QIcon shownIcon("shown.png");
    IconCache::insert(m_appPath, shownIcon);

    AppInfo appInfo;
    appInfo.iconId = 1;
    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/false);

    QIcon icon;
    ASSERT_TRUE(IconCache::find(m_appPath, icon));
    ASSERT_EQ(icon.cacheKey(), shownIcon.cacheKey());

    // The unread file has no icon
    emit m_appInfoManager.lookupInfoFinished(m_appPath, AppInfo(), /*withSign=*/false);
    ASSERT_FALSE(IconCache::find(m_appPath, icon));
}

// The stored info doesn't look up the file, the later usual one does
TEST_F(AppInfoCacheTest, storedAppInfo)
{
    EXPECT_CALL(m_appInfoManager, lookupAppInfo(_, _)).Times(0);

    ASSERT_EQ(m_appInfoCache.storedAppName(m_appPath), "cached.exe");
    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(m_appPath, /*withSign=*/false)).Times(1);
    m_appInfoCache.appInfo(m_appPath);
    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    // The changed file's info: its modification time isn't checked
    AppInfo appInfo;
    appInfo.iconId = 1;
    appInfo.fileDescription = "Cached";

    emit m_appInfoManager.lookupInfoFinished(m_appPath, appInfo, /*withSign=*/false);

    EXPECT_CALL(m_appInfoManager, lookupAppInfo(_, _)).Times(0);
    ASSERT_EQ(m_appInfoCache.storedAppName(m_appPath), "Cached");
}
