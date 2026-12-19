#pragma once

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <googletest.h>

#include <appinfo/appinfo.h>
#include <appinfo/appsignutil.h>

class AppSignUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void AppSignUtilTest::SetUp() { }

void AppSignUtilTest::TearDown() { }

namespace {

void writeFile(const QString &filePath, const QByteArray &data)
{
    QFile file(filePath);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(data), data.size());
}

}

TEST_F(AppSignUtilTest, catalogSigned)
{
    const QString filePath = "C:/Windows/System32/cmd.exe";

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));

    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignValid));
    ASSERT_EQ(appInfo.signer, "CN=Microsoft Windows, O=Microsoft Corporation, C=US");
    ASSERT_EQ(appInfo.signerName, "Microsoft Windows");
    ASSERT_TRUE(appInfo.signerSubject.startsWith("CN=Microsoft Windows, "));
    // Microsoft Root Certificate Authority 2010
    ASSERT_EQ(appInfo.signerRoot.toHex().toUpper(), "3B1EFD3A66EA28B16697394703A72CA340A05BD5");
    ASSERT_EQ(appInfo.fileHash.size(), 32);

    ASSERT_TRUE(appInfo.fileKey.hasUsn());
    ASSERT_EQ(appInfo.fileKey.size, QFileInfo(filePath).size());
}

TEST_F(AppSignUtilTest, catalogSignedCopy)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));

    // The catalog signs the content's hash, not the path
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignValid));
    ASSERT_EQ(appInfo.signer, "CN=Microsoft Windows, O=Microsoft Corporation, C=US");
}

TEST_F(AppSignUtilTest, unsignedModifiedCopy)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));
    {
        QFile file(filePath);
        ASSERT_TRUE(file.open(QIODevice::Append));
        ASSERT_EQ(file.write("1"), 1);
    }

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));

    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignUnsigned));
    ASSERT_TRUE(appInfo.signer.isEmpty());
    ASSERT_TRUE(appInfo.signerRoot.isEmpty());
    ASSERT_EQ(appInfo.fileHash.size(), 32);
}

TEST_F(AppSignUtilTest, missingFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    AppInfo appInfo;
    ASSERT_FALSE(AppSignUtil::getSignInfo(tempDir.filePath("missing.exe"), appInfo));

    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignError));
    ASSERT_FALSE(appInfo.fileKey.hasUsn());
}

TEST_F(AppSignUtilTest, fileKeyOnRewrite)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("test.exe");
    writeFile(filePath, "1234");

    AppInfo appInfo1;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo1));
    ASSERT_TRUE(appInfo1.fileKey.hasUsn());

    const QDateTime modTime = QFileInfo(filePath).lastModified();

    // The same size and modification time
    writeFile(filePath, "4321");
    {
        QFile file(filePath);
        ASSERT_TRUE(file.open(QIODevice::ReadWrite));
        ASSERT_TRUE(file.setFileTime(modTime, QFileDevice::FileModificationTime));
    }
    ASSERT_EQ(QFileInfo(filePath).lastModified(), modTime);

    AppInfo appInfo2;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo2));

    const AppFileKey &key1 = appInfo1.fileKey;
    const AppFileKey &key2 = appInfo2.fileKey;

    ASSERT_EQ(key2.volumeSerial, key1.volumeSerial);
    ASSERT_EQ(key2.size, key1.size);
    ASSERT_EQ(key2.fileId, key1.fileId);
    ASSERT_NE(key2.usn, key1.usn);
    ASSERT_NE(appInfo2.fileHash, appInfo1.fileHash);

    // Read by the file's attributes only
    ASSERT_TRUE(AppSignUtil::readFileKey(filePath).isSameContent(key2));
}
