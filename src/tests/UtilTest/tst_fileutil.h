#pragma once

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>

#include <util/fileutil.h>
#include <util/processinfo.h>
#include <util/stringutil.h>

class FileUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void FileUtilTest::SetUp() { }

void FileUtilTest::TearDown() { }

TEST_F(FileUtilTest, paths)
{
    const QString driveC("C:");

    const QString kernelNameC = FileUtil::driveToKernelName(driveC);
    ASSERT_TRUE(kernelNameC.startsWith("\\Device\\HarddiskVolume", Qt::CaseSensitive));

    ASSERT_EQ(FileUtil::kernelNameToDrive(kernelNameC), driveC);

    const QString subPathBack("\\test\\");
    const QString subPath = QString(subPathBack).replace(QLatin1Char('\\'), QLatin1Char('/'));

    const QString kernelPath = kernelNameC + subPathBack;
    const QString pathBack = driveC + subPathBack;
    const QString path = driveC + subPath;

    ASSERT_EQ(FileUtil::kernelPathToPath(kernelPath), pathBack);
    ASSERT_EQ(FileUtil::pathToKernelPath(path, /*lower=*/false), kernelPath);
}

TEST_F(FileUtilTest, mupPath)
{
    const QString path(R"(\device\mup\vmware-host\shared folders\d\test.exe)");

    ASSERT_EQ(FileUtil::kernelPathToPath(path), path);
}

TEST_F(FileUtilTest, networkPath)
{
    // Not of a network drive
    const QStringList paths = { QString(), "C:", R"(C:\test\a.exe)", "C:/test/a.exe",
        R"(\\server\share\a.exe)", FileUtil::systemApp(), FileUtil::svcHostServicePath("dnscache"),
        R"(# Z:\a.exe)" };

    for (const QString &path : paths) {
        ASSERT_TRUE(FileUtil::drivePathNetworkName(path).isEmpty());
        ASSERT_EQ(FileUtil::networkPath(path), path);
    }
}

TEST_F(FileUtilTest, drivePathToNetworkPath)
{
    const QString networkName(R"(\\server\Shared Files)");

    const auto toNetworkPath = [&](const QString &path) {
        return FileUtil::drivePathToNetworkPath(path, networkName);
    };

    ASSERT_EQ(toNetworkPath(R"(Z:\Test\a.exe)"), R"(\\server\Shared Files\Test\a.exe)");
    ASSERT_EQ(toNetworkPath("z:/Test/**"), R"(\\server\Shared Files/Test/**)");
    ASSERT_EQ(toNetworkPath(R"(Z:\)"), R"(\\server\Shared Files\)");

    // Only the path's start
    for (const QString &path : { QString("Z:"), QString("Z:a.exe"), QString(R"("Z:\a.exe")"),
                 QString(R"(\\other\share\Z:\a.exe)") }) {
        ASSERT_EQ(toNetworkPath(path), path);
    }

    // Not a network drive
    ASSERT_EQ(FileUtil::drivePathToNetworkPath(R"(C:\a.exe)", {}), R"(C:\a.exe)");
}

TEST_F(FileUtilTest, systemPath)
{
    ASSERT_EQ(FileUtil::pathToKernelPath("System", /*lower=*/true), FileUtil::systemApp());
}

TEST_F(FileUtilTest, svcHostExe)
{
    const QString systemRoot = qEnvironmentVariable("SystemRoot");

    ASSERT_TRUE(FileUtil::isSvcHostExe(systemRoot + R"(\System32\SVCHOST.EXE)"));
    ASSERT_FALSE(FileUtil::isSvcHostExe(systemRoot + R"(\SysWOW64\svchost.exe)"));
}

TEST_F(FileUtilTest, validFileName)
{
    ASSERT_EQ(FileUtil::validFileName(R"(a\b/c:d*e?f"g<h>i|j)"), "a_b_c_d_e_f_g_h_i_j");
    ASSERT_EQ(FileUtil::validFileName("a\tb\nc"), "a_b_c");
    ASSERT_EQ(FileUtil::validFileName("Zone 1. Ads (list)"), "Zone 1. Ads (list)");
}

TEST_F(FileUtilTest, devicePathToPath)
{
    ASSERT_EQ(FileUtil::devicePathToPath(R"(\\?\C:\Dir\A.exe)"), R"(C:\Dir\A.exe)");
    ASSERT_EQ(
            FileUtil::devicePathToPath(R"(\\?\UNC\Server\Share\A.exe)"), R"(\\Server\Share\A.exe)");

    // Not the device ones
    ASSERT_EQ(FileUtil::devicePathToPath(R"(C:\Dir\A.exe)"), R"(C:\Dir\A.exe)");
    ASSERT_EQ(FileUtil::devicePathToPath(R"(\\Server\Share\A.exe)"), R"(\\Server\Share\A.exe)");
    ASSERT_EQ(FileUtil::devicePathToPath({}), QString());
}

TEST_F(FileUtilTest, realPath)
{
    ASSERT_EQ(FileUtil::realPath(FileUtil::systemApp()), FileUtil::systemApp());

    /* The SystemRoot's case may differ from the stored one, e.g. "C:\WINDOWS" */
    const auto taskMgrPath = qEnvironmentVariable("SystemRoot") + R"(\System32\Taskmgr.exe)";
    const auto taskMgrRealPath = FileUtil::realPath(taskMgrPath.toLower());

    ASSERT_EQ(taskMgrRealPath.compare(taskMgrPath, Qt::CaseInsensitive), 0);
    ASSERT_TRUE(taskMgrRealPath.endsWith(R"(\System32\Taskmgr.exe)"));
}

TEST_F(FileUtilTest, realPathCase)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(QDir(tempDir.path()).mkdir("MiXeD"));

    QFile file(tempDir.filePath("MiXeD/FiLe.txt"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.close();

    const auto filePath = QDir::toNativeSeparators(file.fileName());
    const auto realPath = FileUtil::realPath(filePath.toLower());

    ASSERT_EQ(realPath.compare(filePath, Qt::CaseInsensitive), 0);
    ASSERT_TRUE(realPath.endsWith(R"(\MiXeD\FiLe.txt)"));
}

TEST_F(FileUtilTest, readFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("file.txt");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "A"));

    QString text;
    ASSERT_TRUE(FileUtil::readFile(filePath, text));
    ASSERT_EQ(text, "A");

    ASSERT_TRUE(FileUtil::writeFile(filePath, QString()));
    ASSERT_TRUE(FileUtil::readFile(filePath, text));
    ASSERT_EQ(text, QString());

    ASSERT_FALSE(FileUtil::readFile(tempDir.path(), text));
    ASSERT_FALSE(FileUtil::readFile(tempDir.filePath("none.txt"), text));
}

TEST_F(FileUtilTest, fileChecksum)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("file.bin");

    // Empty, small and larger than the read buffer
    for (const QByteArray &data : { QByteArray(), QByteArray("abc"), QByteArray(100001, 'x') }) {
        ASSERT_TRUE(FileUtil::writeFileData(filePath, data));

        QString checksum;
        ASSERT_TRUE(FileUtil::fileChecksum(filePath, checksum));
        ASSERT_EQ(checksum, StringUtil::cryptoChecksum(data));
    }

    QString checksum;
    ASSERT_FALSE(FileUtil::fileChecksum(tempDir.path(), checksum));
    ASSERT_FALSE(FileUtil::fileChecksum(tempDir.filePath("none.bin"), checksum));
    ASSERT_EQ(checksum, QString());
}

TEST_F(FileUtilTest, process)
{
    const ProcessInfo pi(ProcessInfo::currentPid());

    ASSERT_TRUE(pi.isValid());
    ASSERT_FALSE(pi.path().isEmpty());
    ASSERT_NE(pi.createTime(), 0);
    ASSERT_TRUE(pi.commandLine().contains("UtilTest", Qt::CaseInsensitive));
}
