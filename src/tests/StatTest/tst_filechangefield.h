#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <form/prog/pages/general/filechangefield.h>
#include <util/ioc/ioccontainer.h>

class FileChangeFieldTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
};

void FileChangeFieldTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
}

void FileChangeFieldTest::TearDown() { }

// The file is taken as the snapshot only when its signer is known
TEST_F(FileChangeFieldTest, fileSnapshot)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Other";
    appInfo.fileHash = "b";

    AppInfo errorInfo = appInfo;
    errorInfo.signStatus = AppInfo::SignError;
    errorInfo.signer.clear();

    const AppFileSnapshot snapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    FileChangeField field;
    field.initialize(/*accept=*/true);

    // The first snapshot
    field.setAppInfo(errorInfo, {});
    ASSERT_TRUE(field.fileSnapshot({}).isEmpty());

    field.setAppInfo(appInfo, {});
    ASSERT_EQ(field.fileSnapshot({}).hash, appInfo.fileHash);

    // The accepted change
    field.setAppInfo(errorInfo, snapshot);
    ASSERT_EQ(field.fileSnapshot(snapshot).hash, snapshot.hash);
    ASSERT_TRUE(field.isHidden());

    field.setAppInfo(appInfo, snapshot);
    ASSERT_EQ(field.fileSnapshot(snapshot).hash, appInfo.fileHash);
}

// The snapshot updated by the Service, while the field is shown, isn't replaced by the former one
TEST_F(FileChangeFieldTest, updatedFileSnapshot)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.fileHash = "a";

    const AppFileSnapshot snapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };
    const AppFileSnapshot updatedSnapshot = { .version = "2.0", .signer = "CN=Test", .hash = "b" };

    for (const bool accept : { false, true }) {
        FileChangeField field;
        field.initialize(accept);

        field.setAppInfo(appInfo, snapshot);
        ASSERT_EQ(field.fileSnapshot(updatedSnapshot).hash, updatedSnapshot.hash);

        // The first one is taken by the Service
        field.setAppInfo(appInfo, {});
        ASSERT_EQ(field.fileSnapshot(snapshot).hash, snapshot.hash);
    }

    // The change isn't accepted
    appInfo.signer = "CN=Other";
    appInfo.fileHash = "c";

    FileChangeField field;
    field.initialize(/*accept=*/false);

    field.setAppInfo(appInfo, snapshot);
    ASSERT_EQ(field.fileSnapshot(updatedSnapshot).hash, updatedSnapshot.hash);
}
