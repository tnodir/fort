#pragma once

#include <QSignalSpy>

#include "tst_appfilemanager.h"

// A mask with the snapshots of its two files
class MaskAlertFileTest : public AppFileManagerTest
{
    // Test interface
protected:
    void SetUp();

    // Replaces the path's file and starts its process
    void runFile(const QString &path, const QByteArray &fileHash);

    QString alertFilePath();
    bool waitAlertFile(const QString &path);

protected:
    quint32 m_pid = 0;
    qint64 m_appId = 0;

    QString m_aPath;
    QString m_bPath;

    QHash<QString, AppInfo> m_freshInfos; // of the paths' current files
};

void MaskAlertFileTest::SetUp()
{
    AppFileManagerTest::SetUp();

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault([&](const QString &path, AppInfo &appInfo) {
                appInfo = m_freshInfos.value(FileUtil::normalizePath(path));
                return appInfo.isSignChecked();
            });

    const QString dirPath = FileUtil::toNativeSeparators(m_tempDir.path());
    m_aPath = FileUtil::normalizePath(dirPath + "\\a.exe");
    m_bPath = FileUtil::normalizePath(dirPath + "\\b.exe");

    m_appId = addApp(dirPath + "\\**", /*publisherId=*/0);
    ASSERT_NE(m_appId, 0);

    runFile(m_aPath, "old");
    runFile(m_bPath, "old");
    ASSERT_FALSE(isAppAlerted(m_appId));
}

void MaskAlertFileTest::runFile(const QString &path, const QByteArray &fileHash)
{
    ASSERT_TRUE(FileUtil::writeFile(path, fileHash));

    AppInfo appInfo = readInfo();
    appInfo.fileHash = fileHash;

    m_freshInfos.insert(path, appInfo);

    checkProcFile(++m_pid, appInfo, m_appId, path);
}

QString MaskAlertFileTest::alertFilePath()
{
    return m_confAppManager.appById(m_appId).alertFilePath;
}

bool MaskAlertFileTest::waitAlertFile(const QString &path)
{
    return QTest::qWaitFor([&] { return alertFilePath() == path; }, 1000);
}

// The user accepts the mask's alerted file only: its other changed file is alerted again
TEST_F(MaskAlertFileTest, alertedFileAccepted)
{
    runFile(m_aPath, "new");
    runFile(m_bPath, "new");

    App app = m_confAppManager.appById(m_appId);
    ASSERT_TRUE(app.alerted);
    ASSERT_EQ(app.alertFilePath, m_aPath);

    app.fileSnapshot = m_freshInfos.value(m_aPath).fileSnapshot();

    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_FALSE(isAppAlerted(m_appId));
    ASSERT_EQ(appFileHash(m_appId, m_aPath), QByteArray("new"));
    ASSERT_EQ(appFileHash(m_appId, m_bPath), QByteArray("old"));

    runFile(m_aPath, "new");
    ASSERT_FALSE(isAppAlerted(m_appId));

    runFile(m_bPath, "new");
    ASSERT_EQ(alertFilePath(), m_bPath);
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

// The alert keeps its first file, while its change isn't accepted
TEST_F(MaskAlertFileTest, changedFileKept)
{
    runFile(m_aPath, "new");
    ASSERT_EQ(alertFilePath(), m_aPath);

    runFile(m_bPath, "new");
    ASSERT_EQ(alertFilePath(), m_aPath);

    // Changed since its last check: it isn't known, whether there is anything to accept
    m_freshInfos.remove(m_aPath);

    runFile(m_bPath, "new2");
    ASSERT_EQ(alertFilePath(), m_aPath);
}

// The alert's first file is restored: the next changed one takes its place and alerts
TEST_F(MaskAlertFileTest, restoredFileReplaced)
{
    QSignalSpy alertedSpy(&m_confAppManager, &ConfAppManager::appAlerted);

    runFile(m_aPath, "new");
    runFile(m_aPath, "old");
    ASSERT_EQ(alertFilePath(), m_aPath);
    ASSERT_TRUE(alertedSpy.wait(1000));

    runFile(m_bPath, "new");
    ASSERT_EQ(alertFilePath(), m_bPath);
    ASSERT_TRUE(isAppAlerted(m_appId));
    ASSERT_TRUE(alertedSpy.wait(1000));

    // The replaced one doesn't come back
    runFile(m_aPath, "new");
    ASSERT_EQ(alertFilePath(), m_bPath);
}

TEST_F(MaskAlertFileTest, deletedFileReplaced)
{
    runFile(m_aPath, "new");
    ASSERT_EQ(alertFilePath(), m_aPath);

    ASSERT_TRUE(FileUtil::removeFile(m_aPath));

    runFile(m_bPath, "new");
    ASSERT_EQ(alertFilePath(), m_bPath);
}

// The other file is alerted already, when the alert's one is restored
TEST_F(MaskAlertFileTest, restoredFileReplacedByAlerted)
{
    runFile(m_aPath, "new");
    runFile(m_bPath, "new");
    ASSERT_EQ(alertFilePath(), m_aPath);

    runFile(m_aPath, "old");
    ASSERT_TRUE(waitAlertFile(m_bPath));
    ASSERT_TRUE(isAppAlerted(m_appId));
}
