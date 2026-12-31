#pragma once

#include <QSignalSpy>

#include "tst_appfilemanager.h"

class AppPublisherTest : public AppFileManagerTest
{
protected:
    Publisher addTestTrustedPublisher();

    static AppInfo publisherInfo(const Publisher &publisher);
};

Publisher AppPublisherTest::addTestTrustedPublisher()
{
    Publisher publisher = addTestPublisher();

    m_confPublisherManager.addTrustedPublisher(publisher);

    return publisher;
}

AppInfo AppPublisherTest::publisherInfo(const Publisher &publisher)
{
    AppInfo appInfo = signedInfo("1.0", "a");
    appInfo.signer = publisher.signer;
    appInfo.signerRoot = QByteArray::fromHex(publisher.roots.constFirst().toLatin1());

    return appInfo;
}

// An unknown program's file of a trusted publisher: its Program is added as asked without the trust
// and listed as new, without an alert
TEST_F(AppPublisherTest, addPublisherApp)
{
    const Publisher publisher = addTestTrustedPublisher();
    ASSERT_TRUE(publisher.isValid());

    const AppInfo appInfo = publisherInfo(publisher);

    QSignalSpy alertSpy(&m_confAppManager, &ConfAppManager::appAlerted);

    // The new programs aren't logged
    ASSERT_FALSE(m_confManager.conf().logApp());
    checkProcFile(1, appInfo, /*appId=*/0);
    ASSERT_FALSE(m_confAppManager.appByPath(appPath).isValid());

    m_confManager.conf().setLogApp(true);

    // Not of a publisher
    checkProcFile(1, readInfo(), /*appId=*/0);
    ASSERT_FALSE(m_confAppManager.appByPath(appPath).isValid());

    checkProcFile(1, appInfo, /*appId=*/0);

    const App app = m_confAppManager.appByPath(appPath);
    ASSERT_TRUE(app.isValid());
    ASSERT_EQ(app.action(), App::ActionAsk);
    ASSERT_TRUE(app.trustPublisher);
    ASSERT_EQ(app.publisherId, publisher.publisherId);
    ASSERT_FALSE(app.checkFileChanges);

    ASSERT_TRUE(app.alerted);
    ASSERT_FALSE(app.isAlertAsked());
    ASSERT_FALSE(m_confAppManager.hasAskedAlerts());

    QTest::qWait(200);
    ASSERT_EQ(alertSpy.count(), 0);

    // The same file's other process
    checkProcFile(2, appInfo, /*appId=*/0);
    ASSERT_EQ(m_confAppManager.appByPath(appPath).appId, app.appId);

    // The file can't be verified: it isn't another publisher's one
    AppInfo failedInfo = readInfo();
    failedInfo.signStatus = AppInfo::SignError;
    checkProcFile(3, failedInfo, app.appId);
    ASSERT_TRUE(m_confAppManager.appById(app.appId).trustPublisher);

    // A Rule's alert keeps the trust
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId));
    ASSERT_TRUE(m_confAppManager.appById(app.appId).trustPublisher);

    // Another publisher's file at the path is asked about
    checkProcFile(3, readInfo(), app.appId);
    const App otherApp = m_confAppManager.appById(app.appId);
    ASSERT_FALSE(otherApp.trustPublisher);
    ASSERT_EQ(otherApp.publisherId, 0);
    ASSERT_TRUE(otherApp.checkFileChanges);
    ASSERT_EQ(otherApp.action(), App::ActionAsk);
    ASSERT_TRUE(m_confAppManager.hasAskedAlerts());
    ASSERT_EQ(m_confAppManager.alertedAppIds(/*onlyAsked=*/true), QVector<qint64>({ app.appId }));
    ASSERT_TRUE(QTest::qWaitFor([&] { return alertSpy.count() == 1; }, 1000));
}

// A tool running others' code isn't covered by its trusted publisher
TEST_F(AppPublisherTest, addPublisherAppOfExcludedFile)
{
    const Publisher publisher = addTestTrustedPublisher();
    ASSERT_TRUE(publisher.isValid());

    m_confManager.conf().setLogApp(true);

    constexpr char excludedPath[] = "C:\\test\\curl.exe";

    checkProcFile(1, publisherInfo(publisher), /*appId=*/0, excludedPath);
    ASSERT_FALSE(m_confAppManager.appByPath(excludedPath).isValid());
}

// Another publisher's mask blocks the file, when its publisher isn't trusted anymore
TEST_F(AppPublisherTest, addPublisherAppOfOtherMask)
{
    const Publisher publisher = addTestTrustedPublisher();
    ASSERT_TRUE(publisher.isValid());

    Publisher other = publisher;
    other.publisherId = 0;
    other.signer = "CN=Other, O=Other Inc, C=US";
    ASSERT_TRUE(m_confPublisherManager.addPublisher(other));

    m_confManager.conf().setLogApp(true);

    const qint64 maskAppId = addApp("C:\\mask\\**", other.publisherId);
    ASSERT_NE(maskAppId, 0);

    ASSERT_EQ(m_confPublisherManager.publisherMaskAppIds(maskFilePath),
            QVector<qint64>({ maskAppId }));
    ASSERT_TRUE(m_confPublisherManager.publisherMaskAppIds(appPath).isEmpty());

    checkProcFile(1, publisherInfo(publisher), /*appId=*/0, maskFilePath);
    ASSERT_FALSE(m_confAppManager.appByPath(maskFilePath).isValid());
}

// The publisher's mask decides its files itself: no Program is added over it
TEST_F(AppPublisherTest, addPublisherAppOfMask)
{
    const Publisher publisher = addTestTrustedPublisher();
    ASSERT_TRUE(publisher.isValid());

    m_confManager.conf().setLogApp(true);

    ASSERT_NE(addApp("C:\\mask\\**", publisher.publisherId), 0);

    checkProcFile(1, publisherInfo(publisher), /*appId=*/0, maskFilePath);
    ASSERT_FALSE(m_confAppManager.appByPath(maskFilePath).isValid());

    // Its trust is disabled
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisher.publisherId, false));

    checkProcFile(2, publisherInfo(publisher), /*appId=*/0);
    ASSERT_FALSE(m_confAppManager.appByPath(appPath).isValid());
}
