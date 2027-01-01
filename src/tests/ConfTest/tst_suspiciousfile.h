#pragma once

#include <googletest.h>

#include <appinfo/suspiciousfile.h>
#include <conf/app.h>

class SuspiciousFileTest : public Test
{
protected:
    static QString folderName(const char *path, const QString &systemDrive = "C:")
    {
        return SuspiciousFile(path, /*isHidden=*/false, systemDrive).folderName();
    }
};

TEST_F(SuspiciousFileTest, folders)
{
    ASSERT_EQ(folderName(R"(C:\a.exe)"), R"(C:\)");
    ASSERT_EQ(folderName(R"(C:\ProgramData\a.exe)"), "ProgramData");
    ASSERT_EQ(folderName(R"(C:\ProgramData\Microsoft\Windows\Start Menu\Programs\Startup\a.exe)"),
            "Startup");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Local\a.exe)"), R"(AppData\Local)");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Local\Temp\a.exe)"), "Temp");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Roaming\a.exe)"), R"(AppData\Roaming)");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Roaming\Microsoft\Windows\Start Menu\Programs)"
                         R"(\Startup\a.exe)"),
            "Startup");

    // As the driver logs it
    ASSERT_EQ(folderName(R"(c:\users\me\appdata\local\temp\a.exe)"), "Temp");
}

TEST_F(SuspiciousFileTest, otherFolders)
{
    // The subfolders
    ASSERT_EQ(folderName(R"(C:\Dir\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\ProgramData\Dir\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Local\Dir\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Local\Temp\Dir\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Users\Me\AppData\Roaming\Dir\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Users\Me\Dir\AppData\Local\Temp\a.exe)"), "");

    ASSERT_EQ(folderName(R"(C:\Program Files\App\a.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Windows\System32\curl.exe)"), "");
    ASSERT_EQ(folderName(R"(C:\Users\Me\a.exe)"), "");
    ASSERT_EQ(folderName(R"(\\server\share\a.exe)"), "");
}

TEST_F(SuspiciousFileTest, systemDrive)
{
    ASSERT_EQ(folderName(R"(D:\a.exe)"), "");
    ASSERT_EQ(folderName(R"(D:\ProgramData\a.exe)"), "");

    ASSERT_EQ(folderName(R"(D:\a.exe)", "D:"), R"(D:\)");
    ASSERT_EQ(folderName(R"(D:\ProgramData\a.exe)", "D:"), "ProgramData");
    ASSERT_EQ(folderName(R"(C:\ProgramData\a.exe)", "D:"), "");

    // The actual one
    const QString systemDrive = FileUtil::systemDrive();
    ASSERT_EQ(systemDrive.size(), 2);
    ASSERT_TRUE(FileUtil::isDriveFilePath(systemDrive));

    const SuspiciousFile file(systemDrive + R"(\ProgramData\a.exe)", /*isHidden=*/false);
    ASSERT_EQ(file.folderName(), "ProgramData");
}

TEST_F(SuspiciousFileTest, notFiles)
{
    for (const QString &path :
            { QString(), FileUtil::systemApp(), FileUtil::svcHostServicePath("Dnscache") }) {
        const SuspiciousFile file(path, /*isHidden=*/true, "C:");

        ASSERT_FALSE(file.isHidden());
        ASSERT_EQ(file.reasonsText(), "");
    }
}

TEST_F(SuspiciousFileTest, maskFile)
{
    App app;
    app.isWildcard = true;
    app.appOriginPath = app.appPath = R"(C:\ProgramData\*)";

    ASSERT_EQ(SuspiciousFile(app.snapshotFilePath(), false, "C:").reasonsText(), "");

    app.alertFilePath = R"(C:\programdata\a.exe)";

    ASSERT_EQ(SuspiciousFile(app.snapshotFilePath(), false, "C:").folderName(), "ProgramData");
}

TEST_F(SuspiciousFileTest, reasonsText)
{
    const auto text = [](const char *path, bool isHidden) {
        return SuspiciousFile(path, isHidden, "C:").reasonsText();
    };

    ASSERT_EQ(text(R"(C:\Dir\a.exe)", false), "");
    ASSERT_EQ(text(R"(C:\Dir\a.exe)", true), "hidden");
    ASSERT_EQ(text(R"(C:\ProgramData\a.exe)", false), "file in the ProgramData folder");
    ASSERT_EQ(text(R"(C:\ProgramData\a.exe)", true), "file in the ProgramData folder, hidden");
}
