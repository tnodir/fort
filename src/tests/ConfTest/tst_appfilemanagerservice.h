#pragma once

#include "tst_appfilemanager.h"

// A service's name has no file of its own: its snapshot is neither taken nor compared
TEST_F(AppFileManagerTest, serviceSnapshot)
{
    App app;
    app.appOriginPath = app.appPath = FileUtil::svcHostServicePath("bits");
    app.fileSnapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
    ASSERT_FALSE(app.hasSnapshotCheck(IniOptions::FileChangeAskAny));

    // The service's changed DLL
    AppInfo appInfo = readInfo();
    appInfo.fileHash = "b";

    collectAnswers();
    checkProcFile(1, appInfo, app.appId, app.appPath);

    ASSERT_TRUE(waitAnswer(1));
    ASSERT_FALSE(m_answers[1].changed);
    ASSERT_FALSE(m_answers[1].unverified);
    ASSERT_FALSE(isAppAlerted(app.appId));
    ASSERT_EQ(appFileHash(app.appId, app.appPath), "a");

    // Without a snapshot
    ASSERT_NE(addApp(FileUtil::svcHostServicePath("dnscache"), /*publisherId=*/0), 0);
    ASSERT_NE(addApp(appPath, /*publisherId=*/0), 0);

    const QSet<QString> expectedPaths = { FileUtil::normalizePath(appPath) };
    ASSERT_EQ(m_confAppManager.noSnapshotAppPaths(), expectedPaths);
}

// A service's publisher is its DLL's one: the process's file is svchost.exe
TEST_F(AppFileManagerTest, servicePublisher)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const QString servicePath = FileUtil::svcHostServicePath("bits");

    const qint64 appId = addApp(servicePath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    collectAnswers();

    AppInfo dllInfo = readInfo();
    dllInfo.signStatus = AppInfo::SignValid;
    dllInfo.signer = publisher.signer;
    dllInfo.signerRoot = QByteArray::fromHex(testRoot);

    LogEntryProcSign entry(1, servicePath);
    entry.setAppId(appId);
    entry.setVolumeSerial(1);
    entry.setFileId(3);

    m_appFileManager.logProcSign(entry);

    // The DLL's info is taken at once
    emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), dllInfo);

    ASSERT_TRUE(waitAnswer(1));
    ASSERT_FALSE(m_answers[1].unverified);
    ASSERT_EQ(m_answers[1].publisher_id, publisher.publisherId);
    ASSERT_FALSE(isAppAlerted(appId));
}
