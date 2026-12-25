#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtEndian>

#include <googletest.h>

#include <appinfo/appinfo.h>
#include <appinfo/appsignutil.h>
#include <conf/app.h>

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

// The 64-bit executable's data with a signature's place before the trailing data
QByteArray signaturePlacedExe(QByteArray data, const QByteArray &trailingData)
{
    constexpr int securityDirOffset = 4 + 20 + 112 + 4 * 8; // from the PE header
    constexpr quint32 signatureSize = 16;

    data.resize((data.size() + 7) & ~7);

    const quint32 peOffset = qFromLittleEndian<quint32>(data.constData() + 0x3C);
    char *securityDir = data.data() + peOffset + securityDirOffset;

    qToLittleEndian<quint32>(quint32(data.size()), securityDir);
    qToLittleEndian<quint32>(signatureSize, securityDir + 4);

    return data + QByteArray(signatureSize, '\0') + trailingData;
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

// The unchanged file isn't hashed again
TEST_F(AppSignUtilTest, keptHash)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));

    const auto appendFile = [&] {
        QFile file(filePath);
        return file.open(QIODevice::Append) && file.write("1") == 1;
    };

    ASSERT_TRUE(appendFile());

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));
    ASSERT_TRUE(appInfo.fileKey.hasUsn());

    const QByteArray keptHash(32, 'a');
    appInfo.fileHash = keptHash;

    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));
    ASSERT_EQ(appInfo.fileHash, keptHash);
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignUnsigned));

    // Changed
    ASSERT_TRUE(appendFile());

    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));
    ASSERT_NE(appInfo.fileHash, keptHash);
    ASSERT_EQ(appInfo.fileHash.size(), 32);
}

// The catalogs can't be searched without the file's hash
TEST_F(AppSignUtilTest, notHashedFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("empty.exe");
    writeFile(filePath, {});

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));

    ASSERT_TRUE(appInfo.fileHash.isEmpty());
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignError));
    ASSERT_FALSE(appInfo.signCheckTime.isNull());
}

// Data after the signature: the file has no Authenticode digest, its content is hashed
TEST_F(AppSignUtilTest, dataAfterSignature)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QFile exeFile("C:/Windows/System32/cmd.exe");
    ASSERT_TRUE(exeFile.open(QIODevice::ReadOnly));
    const QByteArray exeData = exeFile.readAll();

    const QString filePath = tempDir.filePath("test.exe");

    const auto signInfo = [&](const QByteArray &trailingData) {
        writeFile(filePath, signaturePlacedExe(exeData, trailingData));

        AppInfo appInfo;
        AppSignUtil::getSignInfo(filePath, appInfo);

        return appInfo;
    };

    const AppInfo appInfo = signInfo("12345678");
    ASSERT_EQ(appInfo.fileHash,
            QCryptographicHash::hash(
                    signaturePlacedExe(exeData, "12345678"), QCryptographicHash::Sha256));
    ASSERT_FALSE(appInfo.isSignValid());
    ASSERT_TRUE(appInfo.signer.isEmpty());

    // Its hash is kept
    AppInfo keptInfo = appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, keptInfo));
    ASSERT_EQ(keptInfo.fileHash, appInfo.fileHash);
    ASSERT_EQ(int(keptInfo.signStatus), int(appInfo.signStatus));

    const AppFileSnapshot snapshot = appInfo.fileSnapshot();
    ASSERT_FALSE(signInfo("12345678")
                    .fileSnapshot()
                    .isChanged(snapshot, IniOptions::FileChangeAskPublisher));

    // Replaced by another such file
    ASSERT_TRUE(signInfo("87654321")
                    .fileSnapshot()
                    .isChanged(snapshot, IniOptions::FileChangeAskPublisher));
}

// The whole file's hash, not the Authenticode digest
TEST_F(AppSignUtilTest, contentHash)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QFile exeFile("C:/Windows/System32/cmd.exe");
    ASSERT_TRUE(exeFile.open(QIODevice::ReadOnly));
    const QByteArray exeData = exeFile.readAll();

    const QString filePath = tempDir.filePath("cmd.exe");
    writeFile(filePath, exeData);

    AppFileKey key;
    const QByteArray contentHash = AppSignUtil::readContentHash(filePath, key);

    ASSERT_EQ(contentHash, QCryptographicHash::hash(exeData, QCryptographicHash::Sha256));
    ASSERT_TRUE(key.hasUsn());
    ASSERT_EQ(key.size, exeData.size());

    AppInfo appInfo;
    ASSERT_TRUE(AppSignUtil::getSignInfo(filePath, appInfo));
    ASSERT_NE(appInfo.fileHash, contentHash);
    ASSERT_TRUE(key.isSameContent(appInfo.fileKey));

    AppFileKey missingKey;
    ASSERT_TRUE(
            AppSignUtil::readContentHash(tempDir.filePath("missing.exe"), missingKey).isEmpty());
    ASSERT_FALSE(missingKey.hasUsn());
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
