#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>

#include <manager/autoupdatemanager.h>
#include <task/taskinfoupdatechecker.h>
#include <task/taskmanager.h>
#include <task/taskupdatechecker.h>
#include <util/fileutil.h>
#include <util/stringutil.h>

class AutoUpdateTest : public Test
{
protected:
    class UpdateChecker : public TaskUpdateChecker
    {
    public:
        using TaskUpdateChecker::downloadFinished;
    };

    static QByteArray releaseJson(const QByteArray &digest);
};

// The signature's asset has its own digest
QByteArray AutoUpdateTest::releaseJson(const QByteArray &digest)
{
    QByteArray assets;

    for (const QByteArray suffix : { "windows-x86", "windows10-arm64", "windows10-x86_64" }) {
        const QByteArray url = "https://localhost/Fort-" + suffix + ".exe";

        assets += R"({"size": 3, "digest": ")" + digest + R"(", "browser_download_url": ")" + url
                + R"("}, {"size": 1, "digest": "sha256:sig", "browser_download_url": ")" + url
                + R"(.sig"},)";
    }
    assets.chop(1);

    return R"({"tag_name": "v99.0.0", "assets": [)" + assets + "]}";
}

TEST_F(AutoUpdateTest, releaseChecksum)
{
    const struct
    {
        QByteArray digest;
        QString checksum;
    } tests[] = {
        { "sha256:0f64dee1", "0f64dee1" },
        { "sha256:0F64DEE1", "0f64dee1" },
        { "sha512:0f64dee1", "" },
        { "", "" },
    };

    for (const auto &test : tests) {
        UpdateChecker checker;
        checker.downloadFinished(releaseJson(test.digest), /*success=*/true);

        ASSERT_EQ(checker.version(), "99.0.0");
        ASSERT_EQ(checker.installer().size, 3);
        ASSERT_EQ(checker.installer().checksum, test.checksum) << test.digest.constData();
    }
}

TEST_F(AutoUpdateTest, sameVersionChangedInstaller)
{
    TaskManager taskManager;
    auto taskInfo = taskManager.taskInfoUpdateChecker();

    QSignalSpy updatedSpy(&taskManager, &TaskManager::appVersionUpdated);
    QSignalSpy downloadedSpy(&taskManager, &TaskManager::appVersionDownloaded);

    const auto processRelease = [&](const QByteArray &digest) {
        UpdateChecker checker;
        checker.downloadFinished(releaseJson(digest), /*success=*/true);

        taskInfo->setTaskWorker(&checker);
        taskInfo->processResult(/*success=*/true);
        taskInfo->setTaskWorker(nullptr);
    };

    processRelease("sha256:0f64dee1");
    ASSERT_EQ(updatedSpy.count(), 1);
    ASSERT_EQ(downloadedSpy.count(), 1);

    processRelease("sha256:0f64dee1");
    ASSERT_EQ(updatedSpy.count(), 1);

    // The user isn't notified again
    processRelease("sha256:0f64dee2");
    ASSERT_EQ(taskInfo->installer().checksum, "0f64dee2");
    ASSERT_EQ(updatedSpy.count(), 2);
    ASSERT_EQ(downloadedSpy.count(), 1);
}

TEST_F(AutoUpdateTest, runChangedInstaller)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    AutoUpdateManager manager(tempDir.path() + '/');
    manager.setFileName("Fort.exe");

    // No file
    manager.setIsDownloaded(true);
    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_FALSE(manager.isDownloaded());

    // Another file of the same size
    manager.setDownloadChecksum(StringUtil::cryptoChecksum("abc"));
    ASSERT_TRUE(FileUtil::writeFileData(manager.installerPath(), "abd"));

    manager.setIsDownloaded(true);
    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_FALSE(manager.isDownloaded());

    // No checksum
    manager.setDownloadChecksum({});

    manager.setIsDownloaded(true);
    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_FALSE(manager.isDownloaded());
}
