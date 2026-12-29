#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>

#include <googletest.h>

#include <util/fileutil.h>
#include <util/osutil.h>

class OsUtilTest : public Test
{
protected:
    void SetUp() override;
    void TearDown() override;

    static QString instTmpFilePath();
    static bool setInstTmpFileAge(int secs);

    // Returns true, if the Installer was waited for: its end is a queued event
    static bool waitInstallerEnd();
};

void OsUtilTest::SetUp()
{
    ASSERT_TRUE(FileUtil::writeFileData(instTmpFilePath(), {}));

    // NTFS gives the creation time of the just removed file to a new one of the same name
    ASSERT_TRUE(setInstTmpFileAge(0));
}

void OsUtilTest::TearDown()
{
    FileUtil::removeFile(instTmpFilePath());
}

QString OsUtilTest::instTmpFilePath()
{
    return FileUtil::pathSlash(FileUtil::appBinLocation()) + "inst.tmp";
}

bool OsUtilTest::setInstTmpFileAge(int secs)
{
    QFile file(instTmpFilePath());

    return file.open(QIODevice::ReadWrite)
            && file.setFileTime(
                    QDateTime::currentDateTime().addSecs(-secs), QFileDevice::FileBirthTime);
}

bool OsUtilTest::waitInstallerEnd()
{
    bool ended = false;

    QObject context;
    QMetaObject::invokeMethod(
            &context,
            [&] {
                OsUtil::endRestartClients();
                ended = true;
            },
            Qt::QueuedConnection);

    OsUtil::waitRestartClients();

    return ended;
}

TEST_F(OsUtilTest, waitRestartClientsNoInstaller)
{
    OsUtil::endRestartClients();

    ASSERT_FALSE(FileUtil::fileExists(instTmpFilePath()));
    ASSERT_FALSE(waitInstallerEnd());
}

TEST_F(OsUtilTest, waitRestartClientsTillEnd)
{
    ASSERT_TRUE(waitInstallerEnd());
    ASSERT_FALSE(FileUtil::fileExists(instTmpFilePath()));
}

TEST_F(OsUtilTest, waitRestartClientsStaleFile)
{
    ASSERT_TRUE(setInstTmpFileAge(3600));

    ASSERT_FALSE(waitInstallerEnd());
    ASSERT_TRUE(FileUtil::fileExists(instTmpFilePath()));
}
