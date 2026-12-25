#pragma once

#include <QDir>
#include <QProcess>
#include <QTemporaryDir>

#include <googletest.h>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <aclapi.h>
#include <sddl.h>

#include <util/filesecurityutil.h>
#include <util/fileutil.h>
#include <util/osutil.h>

// The owner is changed only by an administrator: run it elevated
class FileSecurityUtilTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    QString path(const QString &name) const { return m_tempDir.filePath(name); }

    static bool icacls(const QString &path, const QStringList &args);
    // The Users own the file or folder and may write to it
    static bool giveToUsers(const QString &path);
    static bool makeJunction(const QString &path, const QString &targetPath);
    static bool makeHardLink(const QString &path, const QString &targetPath);

    static QString security(const QString &path);

protected:
    const QString m_dirSecurity =
            "O:BAD:AI(A;OICIID;FA;;;SY)(A;OICIID;FA;;;BA)(A;OICIID;0x1200a9;;;BU)";
    const QString m_fileSecurity = "O:BAD:AI(A;ID;FA;;;SY)(A;ID;FA;;;BA)(A;ID;0x1200a9;;;BU)";
    const QString m_rootSecurity =
            "O:BAD:PAI(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)";

    QTemporaryDir m_tempDir;
};

void FileSecurityUtilTest::SetUp()
{
    if (!OsUtil::isUserAdmin()) {
        GTEST_SKIP() << "Not elevated";
    }

    ASSERT_TRUE(m_tempDir.isValid());
}

bool FileSecurityUtilTest::icacls(const QString &path, const QStringList &args)
{
    return QProcess::execute("icacls.exe", QStringList { QDir::toNativeSeparators(path) } + args)
            == 0;
}

bool FileSecurityUtilTest::giveToUsers(const QString &path)
{
    return icacls(path, { "/grant", "*S-1-5-32-545:F" })
            && icacls(path, { "/setowner", "*S-1-5-32-545", "/L" });
}

bool FileSecurityUtilTest::makeJunction(const QString &path, const QString &targetPath)
{
    return QProcess::execute("cmd.exe",
                   { "/c", "mklink", "/J", QDir::toNativeSeparators(path),
                           QDir::toNativeSeparators(targetPath) })
            == 0;
}

bool FileSecurityUtilTest::makeHardLink(const QString &path, const QString &targetPath)
{
    return CreateHardLinkW((LPCWSTR) QDir::toNativeSeparators(path).utf16(),
            (LPCWSTR) QDir::toNativeSeparators(targetPath).utf16(), nullptr);
}

QString FileSecurityUtilTest::security(const QString &path)
{
    constexpr SECURITY_INFORMATION info = OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION;

    const QString nativePath = QDir::toNativeSeparators(path);

    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetNamedSecurityInfoW((LPCWSTR) nativePath.utf16(), SE_FILE_OBJECT, info, nullptr, nullptr,
                nullptr, nullptr, &sd)
            != ERROR_SUCCESS)
        return {};

    QString res;

    LPWSTR text = nullptr;
    if (ConvertSecurityDescriptorToStringSecurityDescriptorW(
                sd, SDDL_REVISION_1, info, &text, nullptr)) {
        res = QString::fromWCharArray(text);
        LocalFree(text);
    }

    LocalFree(sd);

    return res;
}

TEST_F(FileSecurityUtilTest, protectDir)
{
    const QString root = path("root");
    const QString target = path("target");

    ASSERT_TRUE(FileUtil::makePath(root + "/sub/deep"));
    ASSERT_TRUE(FileUtil::makePath(target));
    ASSERT_TRUE(FileUtil::writeFile(root + "/a.config", "a"));
    ASSERT_TRUE(FileUtil::writeFile(root + "/sub/deep/b.exe", "b"));
    ASSERT_TRUE(FileUtil::writeFile(target + "/c.txt", "c"));

    ASSERT_TRUE(giveToUsers(root));
    ASSERT_TRUE(giveToUsers(root + "/a.config"));
    ASSERT_TRUE(giveToUsers(root + "/sub"));
    ASSERT_TRUE(giveToUsers(root + "/sub/deep/b.exe"));

    // The SYSTEM and the Administrators are denied by the file's owner
    ASSERT_TRUE(FileUtil::writeFile(root + "/denied", "d"));
    ASSERT_TRUE(icacls(root + "/denied", { "/setowner", "*S-1-5-32-545" }));
    ASSERT_TRUE(icacls(root + "/denied", { "/inheritance:r", "/grant:r", "*S-1-5-32-545:F" }));

    ASSERT_TRUE(makeJunction(root + "/sub/link", target));
    ASSERT_TRUE(icacls(root + "/sub/link", { "/setowner", "*S-1-5-32-545", "/L" }));

    const QString targetSecurity = security(target);
    const QString targetFileSecurity = security(target + "/c.txt");

    ASSERT_TRUE(FileSecurityUtil::protectDir(root + "/"));

    EXPECT_EQ(security(root), m_rootSecurity);
    EXPECT_EQ(security(root + "/a.config"), m_fileSecurity);
    EXPECT_EQ(security(root + "/denied"), m_fileSecurity);
    EXPECT_EQ(security(root + "/sub"), m_dirSecurity);
    EXPECT_EQ(security(root + "/sub/deep"), m_dirSecurity);
    EXPECT_EQ(security(root + "/sub/deep/b.exe"), m_fileSecurity);

    // The users' link is removed, its target stays
    EXPECT_FALSE(FileUtil::pathExists(root + "/sub/link"));
    EXPECT_EQ(security(target), targetSecurity);
    EXPECT_EQ(security(target + "/c.txt"), targetFileSecurity);

    // A new file inherits the rights
    ASSERT_TRUE(FileUtil::writeFile(root + "/sub/new.txt", "n"));
    EXPECT_TRUE(security(root + "/sub/new.txt")
                    .endsWith("(A;ID;FA;;;SY)(A;ID;FA;;;BA)(A;ID;0x1200a9;;;BU)"));
}

TEST_F(FileSecurityUtilTest, trustedOwnerLink)
{
    const QString root = path("root");
    const QString target = path("target");

    ASSERT_TRUE(FileUtil::makePath(root));
    ASSERT_TRUE(FileUtil::makePath(target));
    ASSERT_TRUE(FileUtil::writeFile(target + "/c.txt", "c"));

    // The users may turn the SYSTEM's empty folder into a link, its owner stays
    ASSERT_TRUE(makeJunction(root + "/link", target));
    ASSERT_TRUE(icacls(root + "/link", { "/setowner", "*S-1-5-18", "/L" }));

    ASSERT_TRUE(FileSecurityUtil::protectDir(root));

    EXPECT_FALSE(FileUtil::pathExists(root + "/link"));
    EXPECT_TRUE(FileUtil::fileExists(target + "/c.txt"));
}

TEST_F(FileSecurityUtilTest, hardLinks)
{
    const QString root = path("root");
    const QString target = path("target");

    ASSERT_TRUE(FileUtil::makePath(root));
    ASSERT_TRUE(FileUtil::makePath(target));

    for (const QString name : { "trusted", "written", "users" }) {
        ASSERT_TRUE(FileUtil::writeFile(target + '/' + name, name));
        ASSERT_TRUE(makeHardLink(root + '/' + name, target + '/' + name));
    }

    const QStringList readOnlyArgs = { "/inheritance:r", "/grant:r", "*S-1-5-18:F",
        "*S-1-5-32-544:F", "*S-1-5-32-545:RX" };

    for (const QString name : { "trusted", "written" }) {
        ASSERT_TRUE(icacls(target + '/' + name, { "/setowner", "*S-1-5-32-544" }));
        ASSERT_TRUE(icacls(target + '/' + name, readOnlyArgs));
    }
    ASSERT_TRUE(icacls(target + "/written", { "/grant", "*S-1-5-11:M" }));
    ASSERT_TRUE(giveToUsers(target + "/users"));

    const QString trustedSecurity = security(target + "/trusted");
    const QString writtenSecurity = security(target + "/written");
    const QString usersSecurity = security(target + "/users");

    ASSERT_TRUE(FileSecurityUtil::protectDir(root));

    EXPECT_TRUE(FileUtil::fileExists(root + "/trusted"));
    EXPECT_EQ(security(target + "/trusted"), trustedSecurity);

    // Only this name of the file is removed
    EXPECT_FALSE(FileUtil::fileExists(root + "/written"));
    EXPECT_TRUE(FileUtil::fileExists(target + "/written"));
    EXPECT_EQ(security(target + "/written"), writtenSecurity);

    EXPECT_FALSE(FileUtil::fileExists(root + "/users"));
    EXPECT_TRUE(FileUtil::fileExists(target + "/users"));
    EXPECT_EQ(security(target + "/users"), usersSecurity);
}

TEST_F(FileSecurityUtilTest, protectedDirKept)
{
    const QString root = path("root");

    ASSERT_TRUE(FileUtil::makePath(root));
    ASSERT_TRUE(FileSecurityUtil::protectDir(root));

    // The administrator's rights
    ASSERT_TRUE(icacls(root, { "/grant", "*S-1-5-11:(OI)(CI)M" }));

    const QString rootSecurity = security(root);
    ASSERT_NE(rootSecurity, m_rootSecurity);

    ASSERT_TRUE(FileSecurityUtil::protectDir(root));
    EXPECT_EQ(security(root), rootSecurity);
}

TEST_F(FileSecurityUtilTest, usersProtectedDir)
{
    const QString root = path("root");

    // Created by a user before the service's install
    ASSERT_TRUE(FileUtil::makePath(root));
    ASSERT_TRUE(icacls(root, { "/setowner", "*S-1-5-32-545" }));
    ASSERT_TRUE(icacls(root, { "/inheritance:r", "/grant:r", "*S-1-5-32-545:(OI)(CI)F" }));

    ASSERT_TRUE(FileSecurityUtil::protectDir(root));
    EXPECT_EQ(security(root), m_rootSecurity);
}

TEST_F(FileSecurityUtilTest, linkOrNoDir)
{
    ASSERT_TRUE(FileUtil::makePath(path("target")));
    ASSERT_TRUE(makeJunction(path("link"), path("target")));

    const QString targetSecurity = security(path("target"));

    EXPECT_FALSE(FileSecurityUtil::protectDir(path("link")));
    EXPECT_FALSE(FileSecurityUtil::protectDir(path("link/")));
    EXPECT_EQ(security(path("target")), targetSecurity);

    EXPECT_FALSE(FileSecurityUtil::protectDir(path("none")));
}

TEST_F(FileSecurityUtilTest, removeDirLink)
{
    const QString link = path("link");
    const QString target = path("target");

    ASSERT_TRUE(FileUtil::makePath(target));
    ASSERT_TRUE(FileUtil::writeFile(target + "/c.txt", "c"));

    // A folder isn't a link, no folder on the first start
    EXPECT_FALSE(FileSecurityUtil::removeDirLink(target + "/"));
    EXPECT_FALSE(FileSecurityUtil::removeDirLink(path("none/")));
    EXPECT_TRUE(FileUtil::fileExists(target + "/c.txt"));

    // The SYSTEM and the Administrators are denied by the link's owner
    ASSERT_TRUE(makeJunction(link, target));
    ASSERT_TRUE(icacls(link, { "/setowner", "*S-1-5-32-545", "/L" }));
    ASSERT_TRUE(icacls(link, { "/inheritance:r", "/grant:r", "*S-1-5-32-545:F", "/L" }));

    EXPECT_TRUE(FileSecurityUtil::removeDirLink(link + "/"));
    EXPECT_FALSE(FileUtil::pathExists(link));
    EXPECT_TRUE(FileUtil::fileExists(target + "/c.txt"));

    // The link's target doesn't exist
    ASSERT_TRUE(FileUtil::makePath(path("temp")));
    ASSERT_TRUE(makeJunction(link, path("temp")));
    ASSERT_TRUE(FileUtil::removePath(path("temp")));

    EXPECT_TRUE(FileSecurityUtil::removeDirLink(link + "/"));
    EXPECT_TRUE(FileUtil::makePath(link));
    EXPECT_FALSE(FileUtil::pathExists(path("temp")));
}
