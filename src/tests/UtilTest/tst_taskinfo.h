#pragma once

#include <googletest.h>

#include <task/taskinfo.h>
#include <task/taskmanager.h>
#include <task/taskworker.h>
#include <util/dateutil.h>

namespace {

constexpr int testRetrySeconds = 10;

class TestTaskWorker : public TaskWorker
{
public:
    using TaskWorker::TaskWorker;

    void run() override { }
    void finish(bool success = false) override { emit finished(success); }
};

// Doesn't call the base's setupTaskWorker(), as TaskInfoAppPurger
class TestTaskInfo : public TaskInfo
{
public:
    explicit TestTaskInfo(TaskManager &taskManager) : TaskInfo(AppPurger, taskManager)
    {
        setMaxRetries(2);
        setRetrySeconds(testRetrySeconds);
    }

    bool processResult(bool success) override { return success; }

    void runAndFinish(bool success)
    {
        run();
        taskWorker()->finish(success);
    }

    void runAndAbort()
    {
        run();
        abortTask();
    }

    bool isRetryPlanned()
    {
        return secondsToRun(DateUtil::now(), /*isFirstRun=*/false) <= testRetrySeconds;
    }

protected:
    void setupTaskWorker() override
    {
        auto worker = new TestTaskWorker(this);
        connect(worker, &TaskWorker::finished, this, &TestTaskInfo::handleFinished);
        setTaskWorker(worker);
    }
};

}

class TaskInfoTest : public Test
{
protected:
    TaskManager m_taskManager;
    TestTaskInfo m_task { m_taskManager };
};

TEST_F(TaskInfoTest, failedRunIsRetried)
{
    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    m_task.runAndFinish(false);
    ASSERT_FALSE(m_task.isRetryPlanned());
}

TEST_F(TaskInfoTest, abortedRunIsNotRetried)
{
    m_task.runAndAbort();
    ASSERT_FALSE(m_task.running());
    ASSERT_FALSE(m_task.isRetryPlanned());

    // The next failure is retried
    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    // An aborted retry too
    m_task.runAndAbort();
    ASSERT_FALSE(m_task.isRetryPlanned());
}
