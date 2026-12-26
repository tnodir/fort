#pragma once

#include <googletest.h>

#include <util/processinfo.h>

class ProcessInfoTest : public Test
{
};

TEST_F(ProcessInfoTest, isCurrentUser)
{
    ASSERT_TRUE(ProcessInfo(ProcessInfo::currentPid()).isCurrentUser());

    ASSERT_FALSE(ProcessInfo(PROC_SYSTEM_PID).isCurrentUser());
    ASSERT_FALSE(ProcessInfo(PROC_INVALID_PID).isCurrentUser());
    ASSERT_FALSE(ProcessInfo(0).isCurrentUser());
}
