#pragma once

#include <log/logentryprocstart.h>

#include "tst_appfilemanager.h"

// The started process's file is looked up till its first snapshot: then the driver requests its
// check
TEST_F(AppFileManagerTest, firstSnapshotProcStart)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    LogEntryProcStart entry;
    entry.setPid(1);
    entry.setKernelPath(appPath);

    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent(entry.path())).Times(1);

    m_appFileManager.logProcStart(entry);
    emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), readInfo());

    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.hash, readInfo().fileHash);

    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent).Times(0);

    m_appFileManager.logProcStart(entry);
}
