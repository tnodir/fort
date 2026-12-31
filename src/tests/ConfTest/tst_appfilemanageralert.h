#pragma once

#include "tst_appfilemanager.h"

// The user accepts the mask's alerted file only: its other changed file is alerted again
TEST_F(AppFileManagerTest, maskAlertedFileAccepted)
{
    const QString aPath = "C:\\mask\\a.exe";
    const QString bPath = "C:\\mask\\b.exe";

    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.fileHash = "old";

    checkProcFile(1, appInfo, appId, aPath);
    checkProcFile(2, appInfo, appId, bPath);
    ASSERT_FALSE(isAppAlerted(appId));

    appInfo.fileHash = "new";

    checkProcFile(3, appInfo, appId, aPath);
    checkProcFile(4, appInfo, appId, bPath);

    App app = m_confAppManager.appById(appId);
    ASSERT_TRUE(app.alerted);
    ASSERT_EQ(app.alertFilePath, FileUtil::normalizePath(aPath));

    app.fileSnapshot = appInfo.fileSnapshot();

    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_EQ(appFileHash(appId, aPath), QByteArray("new"));
    ASSERT_EQ(appFileHash(appId, bPath), QByteArray("old"));

    checkProcFile(5, appInfo, appId, aPath);
    ASSERT_FALSE(isAppAlerted(appId));

    checkProcFile(6, appInfo, appId, bPath);
    ASSERT_EQ(m_confAppManager.appById(appId).alertFilePath, FileUtil::normalizePath(bPath));
}

// The file's change against the Program's snapshot, only if the Program checks it
TEST_F(AppFileManagerTest, isAppFileChanged)
{
    const char *const path = "C:\\mask\\1.0\\app.exe";

    const AppFileSnapshot oldFile = signedInfo("1.0", "a").fileSnapshot();
    const AppFileSnapshot newFile = signedInfo("2.0", "b").fileSnapshot();

    const auto isChanged = [&](const App &app, const QString &filePath = {},
                                   IniOptions::FileChangeAskMode askMode =
                                           IniOptions::FileChangeAskPublisher) {
        return m_confAppManager.isAppFileChanged(
                app, !filePath.isEmpty() ? filePath : QString(path), oldFile, askMode);
    };

    // The exact path's Program
    App app;
    app.appPath = path;
    ASSERT_FALSE(isChanged(app)); // the first file

    app.fileSnapshot = newFile;
    ASSERT_TRUE(isChanged(app));
    ASSERT_FALSE(isChanged(app, path, IniOptions::FileChangeAskNever));

    app.checkFileChanges = false;
    ASSERT_FALSE(isChanged(app));

    // The mask knows the higher version by another path
    App mask;
    mask.isWildcard = true;
    mask.appOriginPath = mask.appPath = "C:\\mask\\**";
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(mask));
    ASSERT_FALSE(isChanged(mask));

    mask.fileSnapshot = newFile;
    ASSERT_TRUE(m_confAppManager.updateAppFileSnapshot(mask, "C:\\mask\\2.0\\app.exe"));

    mask.fileSnapshot = {};
    ASSERT_TRUE(isChanged(mask));
    ASSERT_TRUE(isChanged(mask, "C:/Mask/1.0/App.exe")); // not normalized
    ASSERT_FALSE(isChanged(mask, "C:\\mask\\1.0\\other.exe"));
    ASSERT_FALSE(isChanged(mask, path, IniOptions::FileChangeAskNever));

    // The publisher vouches for the mask's files
    App publisherMask = mask;
    publisherMask.publisherId = 1;
    ASSERT_FALSE(isChanged(publisherMask));

    mask.checkFileChanges = false;
    ASSERT_FALSE(isChanged(mask));
}
