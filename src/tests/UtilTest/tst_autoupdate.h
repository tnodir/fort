#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/confmanager.h>
#include <manager/autoupdatemanager.h>
#include <rpc/autoupdatemanagerrpc.h>
#include <rpc/rpcmanager.h>
#include <task/taskinfoupdatechecker.h>
#include <task/taskmanager.h>
#include <task/taskupdatechecker.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>
#include <util/stringutil.h>

class AutoUpdateTest : public Test
{
protected:
    class UpdateChecker : public TaskUpdateChecker
    {
    public:
        using TaskUpdateChecker::downloadFinished;
    };

    class UpdateManager : public AutoUpdateManager
    {
    public:
        using AutoUpdateManager::AutoUpdateManager;
        using AutoUpdateManager::downloadFinished;
        using AutoUpdateManager::setupTaskManager;
    };

    class ClientUpdateManager : public AutoUpdateManagerRpc
    {
    public:
        using AutoUpdateManagerRpc::AutoUpdateManagerRpc;
        using AutoUpdateManagerRpc::setupManager;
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

TEST_F(AutoUpdateTest, releaseError)
{
    const struct
    {
        QByteArray data;
        QString errorText;
    } tests[] = {
        { R"({"message": "Not Found"})", "No release version" },
        { R"({"tag_name": "v99.0.0", "assets": []})", "No release files" },
        { R"({"tag_name": "v99.0.0", "assets": [{"size": 3}]})", "No release installer" },
        { releaseJson(""), "No release installer's checksum" },
        { releaseJson("sha512:0f64dee1"), "No release installer's checksum" },
        { releaseJson("sha256:0f64dee1"), "" },
    };

    for (const auto &test : tests) {
        UpdateChecker checker;
        checker.downloadFinished(test.data, /*success=*/true);

        ASSERT_EQ(checker.errorText(), test.errorText) << test.data.constData();
    }

    UpdateChecker checker;
    checker.downloadFinished("<html>", /*success=*/true);

    ASSERT_TRUE(checker.errorText().startsWith("JSON error: "));
}

TEST_F(AutoUpdateTest, lastErrorText)
{
    TaskManager taskManager;
    auto taskInfo = taskManager.taskInfoUpdateChecker();

    const auto processRelease = [&](const QByteArray &data, bool success) {
        UpdateChecker checker;
        checker.downloadFinished(data, /*success=*/true);

        taskInfo->setTaskWorker(&checker);
        taskInfo->processResult(success);
        taskInfo->setTaskWorker(nullptr);
    };

    processRelease(releaseJson("sha256:0f64dee1"), /*success=*/true);
    ASSERT_EQ(taskInfo->version(), "99.0.0");
    ASSERT_EQ(taskInfo->lastErrorText(), "");

    // The found version is kept
    processRelease("{}", /*success=*/false);
    ASSERT_EQ(taskInfo->version(), "99.0.0");
    ASSERT_EQ(taskInfo->lastErrorText(), "No release version");

    // The client loads the service's data
    TaskManager clientTaskManager;
    auto clientTaskInfo = clientTaskManager.taskInfoUpdateChecker();

    clientTaskInfo->setData(taskInfo->data());
    ASSERT_EQ(clientTaskInfo->version(), "99.0.0");
    ASSERT_EQ(clientTaskInfo->installer().checksum, "0f64dee1");
    ASSERT_EQ(clientTaskInfo->lastErrorText(), "No release version");

    // The same version
    processRelease(releaseJson("sha256:0f64dee1"), /*success=*/true);
    ASSERT_EQ(taskInfo->lastErrorText(), "");
}

TEST_F(AutoUpdateTest, installerError)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    // The expected size is 0
    UpdateManager manager(tempDir.path() + '/');
    manager.setFileName("Fort.exe");

    manager.downloadFinished("abc", /*success=*/true);
    ASSERT_FALSE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "Installer size mismatch: 3, expected: 0");

    manager.downloadFinished({}, /*success=*/true);
    ASSERT_FALSE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "Installer checksum mismatch");

    // A file instead of the folder
    const QString updateFilePath = tempDir.filePath("update");
    ASSERT_TRUE(FileUtil::writeFileData(updateFilePath, "abc"));

    manager.setDownloadChecksum(StringUtil::cryptoChecksum({}));

    manager.downloadFinished({}, /*success=*/true);
    ASSERT_FALSE(manager.isDownloaded());
    ASSERT_TRUE(manager.errorText().startsWith("Installer save error: "));

    ASSERT_TRUE(FileUtil::removeFile(updateFilePath));
}

TEST_F(AutoUpdateTest, downloadError)
{
    UpdateManager manager("");
    manager.setErrorText("Old error");

    QStringList errorTexts;
    QObject::connect(&manager, &AutoUpdateManager::errorTextChanged,
            [&] { errorTexts << manager.errorText(); });

    QSignalSpy finishedSpy(&manager, &AutoUpdateManager::finished);

    // No URL
    ASSERT_TRUE(manager.startDownload());
    ASSERT_TRUE(manager.isDownloading());
    ASSERT_TRUE(finishedSpy.wait());
    ASSERT_FALSE(manager.isDownloading());

    // The start and the finish
    ASSERT_EQ(errorTexts.size(), 2);
    ASSERT_EQ(errorTexts[0], "");
    ASSERT_TRUE(errorTexts[1].startsWith("Download failed: "));
    ASSERT_GT(errorTexts[1].size(), QString("Download failed: ").size());
}

TEST_F(AutoUpdateTest, clientState)
{
    AutoUpdateManagerRpc manager("");

    QStringList errorTexts;
    QObject::connect(&manager, &AutoUpdateManager::errorTextChanged,
            [&] { errorTexts << manager.errorText(); });

    manager.updateState({ int(AutoUpdateManager::IsDownloading), 3, "Fort.exe", "0f64dee1", "" });
    ASSERT_TRUE(manager.isDownloading());
    ASSERT_EQ(manager.bytesReceived(), 3);
    ASSERT_EQ(manager.fileName(), "Fort.exe");
    ASSERT_EQ(manager.downloadChecksum(), "0f64dee1");

    manager.updateState({ int(AutoUpdateManager::NoFlag), 0, "Fort.exe", "0f64dee1", "Error" });
    ASSERT_FALSE(manager.isDownloading());

    ASSERT_EQ(errorTexts, QStringList({ "Error" }));
}

TEST_F(AutoUpdateTest, clientKeepCurrentVersion)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    IniFileSettings settings(tempDir.filePath("test.ini"));

    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    RpcManager rpcManager;

    ioc.set<FortSettings>(settings);
    ioc.set<ConfManager>(confManager);
    ioc.set<RpcManager>(rpcManager);

    settings.iniOpt().setUpdateKeepCurrentVersion(true);

    ClientUpdateManager manager("");
    manager.setupManager();
    ASSERT_TRUE(manager.hasUpdate());

    // The service's state has no new version
    manager.updateState({ int(AutoUpdateManager::NoFlag), 0, "Fort.exe", "0f64dee1", "Error" });
    ASSERT_TRUE(manager.hasUpdate());

    // The changed option
    QSignalSpy changedSpy(&manager, &AutoUpdateManager::keepCurrentVersionChanged);

    settings.iniOpt().setUpdateKeepCurrentVersion(false);
    emit confManager.iniChanged();
    ASSERT_EQ(changedSpy.count(), 1);
    ASSERT_FALSE(manager.hasUpdate());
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
    ASSERT_TRUE(manager.errorText().startsWith("Installer open error: "));

    // Another file of the same size
    manager.setDownloadChecksum(StringUtil::cryptoChecksum("abc"));
    ASSERT_TRUE(FileUtil::writeFileData(manager.installerPath(), "abd"));

    manager.setIsDownloaded(true);
    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_FALSE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "Installer checksum mismatch");

    // No checksum
    manager.setDownloadChecksum({});

    manager.setIsDownloaded(true);
    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_FALSE(manager.isDownloaded());
}

TEST_F(AutoUpdateTest, notStartedInstaller)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    IniFileSettings settings(tempDir.filePath("test.ini"));

    IocContainer ioc;
    ioc.pinToThread();

    ioc.set<FortSettings>(settings);

    // The right checksum, but not an executable
    AutoUpdateManager manager(tempDir.path() + '/');
    manager.setFileName("Fort.exe");
    manager.setDownloadChecksum(StringUtil::cryptoChecksum("abc"));
    ASSERT_TRUE(FileUtil::writeFileData(manager.installerPath(), "abc"));

    manager.setIsDownloaded(true);

    // The wizard's start may be cancelled by the user
    ASSERT_FALSE(manager.runInstaller(/*silent=*/false));
    ASSERT_TRUE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "");

    ASSERT_FALSE(manager.runInstaller(/*silent=*/true));
    ASSERT_TRUE(manager.isDownloaded());
    ASSERT_TRUE(manager.errorText().startsWith("Installer start error: "));
}

TEST_F(AutoUpdateTest, savedInstallerClearsError)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    IocContainer ioc;
    ioc.pinToThread();

    TaskManager taskManager;
    ioc.set<TaskManager>(taskManager);

    UpdateChecker checker;
    checker.downloadFinished(releaseJson("sha256:" + StringUtil::cryptoChecksum("abc").toLatin1()),
            /*success=*/true);

    auto taskInfo = taskManager.taskInfoUpdateChecker();
    taskInfo->setTaskWorker(&checker);
    taskInfo->processResult(/*success=*/true);
    taskInfo->setTaskWorker(nullptr);

    UpdateManager manager(tempDir.path() + '/');
    manager.setErrorText("Old error");

    // No file
    manager.setupTaskManager();
    ASSERT_FALSE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "Old error");

    ASSERT_TRUE(FileUtil::writeFileData(manager.installerPath(), "abc"));

    emit taskManager.appVersionUpdated();
    ASSERT_TRUE(manager.isDownloaded());
    ASSERT_EQ(manager.errorText(), "");
}

// The Installer's wizard is started by the client itself
TEST_F(AutoUpdateTest, clientInstallerError)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    AutoUpdateManagerRpc manager(tempDir.path() + '/');
    manager.updateState({ int(AutoUpdateManager::IsDownloaded), 3, "Fort.exe", "0f64dee1", "" });

    QStringList errorTexts;
    QObject::connect(&manager, &AutoUpdateManager::errorTextChanged,
            [&] { errorTexts << manager.errorText(); });

    ASSERT_FALSE(manager.runInstaller(/*silent=*/false));
    ASSERT_FALSE(manager.isDownloaded());

    ASSERT_TRUE(FileUtil::writeFileData(manager.installerPath(), "abc"));
    manager.updateState({ int(AutoUpdateManager::IsDownloaded), 3, "Fort.exe", "0f64dee1", "" });

    ASSERT_FALSE(manager.runInstaller(/*silent=*/false));
    ASSERT_FALSE(manager.isDownloaded());

    ASSERT_EQ(errorTexts.size(), 3);
    ASSERT_TRUE(errorTexts[0].startsWith("Installer open error: "));
    ASSERT_EQ(errorTexts[1], "");
    ASSERT_EQ(errorTexts[2], "Installer checksum mismatch");
}
