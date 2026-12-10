#pragma once

#include <QSemaphore>

#include <googletest.h>

#include <util/worker/workerjob.h>
#include <util/worker/workermanager.h>
#include <util/worker/workerobject.h>

namespace {

inline constexpr int JOB_TIMEOUT_MSECS = 5000;

class DoneJob : public WorkerJob
{
public:
    explicit DoneJob(QSemaphore &done) : m_done(done) { }

    void doJob(WorkerManager * /*manager*/) override { m_done.release(); }

private:
    QSemaphore &m_done;
};

// Its workers leave at once when idle and wait for the test before finishing
class LeavingWorkerManager : public WorkerManager
{
public:
    QSemaphore left;
    QSemaphore finish;

protected:
    WorkerObject *createWorker() override;
};

class LeavingWorker : public WorkerObject
{
public:
    explicit LeavingWorker(LeavingWorkerManager *manager) : WorkerObject(manager) { }

    void run() override
    {
        auto manager = static_cast<LeavingWorkerManager *>(this->manager());

        doJobs(/*timeoutMsec=*/0);

        manager->left.release();
        manager->finish.acquire();

        manager->workerFinished();
    }
};

WorkerObject *LeavingWorkerManager::createWorker()
{
    return new LeavingWorker(this);
}

class SemaphoreJob : public WorkerJob
{
public:
    SemaphoreJob(QSemaphore &started, QSemaphore &release, QSemaphore &done) :
        m_started(started), m_release(release), m_done(done)
    {
    }

    void doJob(WorkerManager * /*manager*/) override
    {
        m_started.release();
        m_release.acquire();
        m_done.release();
    }

private:
    QSemaphore &m_started;
    QSemaphore &m_release;
    QSemaphore &m_done;
};

}

class WorkerManagerTest : public Test
{
};

// A job enqueued while the only worker leaves starts another worker
TEST_F(WorkerManagerTest, jobWhileWorkerLeaves)
{
    QSemaphore firstDone, secondDone;

    LeavingWorkerManager manager;
    manager.setMaxWorkersCount(1);

    manager.enqueueJob(WorkerJobPtr(new DoneJob(firstDone)));
    ASSERT_TRUE(firstDone.tryAcquire(1, JOB_TIMEOUT_MSECS));
    ASSERT_TRUE(manager.left.tryAcquire(1, JOB_TIMEOUT_MSECS));

    manager.enqueueJob(WorkerJobPtr(new DoneJob(secondDone)));
    const bool secondDoneBeforeFinish = secondDone.tryAcquire(1, JOB_TIMEOUT_MSECS);

    // Wait for the workers before the semaphores get destroyed
    manager.finish.release(2);
    manager.abortWorkers();

    ASSERT_TRUE(secondDoneBeforeFinish);
}

// An urgent job doesn't wait for the running long job of the only worker
TEST_F(WorkerManagerTest, urgentJobBesideRunningJob)
{
    QSemaphore longStarted, longRelease, longDone;
    QSemaphore urgentStarted, urgentRelease(1), urgentDone;

    WorkerManager manager;
    manager.setMaxWorkersCount(1);

    manager.enqueueJob(WorkerJobPtr(new SemaphoreJob(longStarted, longRelease, longDone)));
    ASSERT_TRUE(longStarted.tryAcquire(1, JOB_TIMEOUT_MSECS));

    manager.enqueueUrgentJob(
            WorkerJobPtr(new SemaphoreJob(urgentStarted, urgentRelease, urgentDone)));
    const bool urgentDoneFirst = urgentDone.tryAcquire(1, JOB_TIMEOUT_MSECS);
    const bool longRunning = (longDone.available() == 0);

    // The manager's destructor waits for the long job
    longRelease.release();

    ASSERT_TRUE(urgentDoneFirst);
    ASSERT_TRUE(longRunning);
    ASSERT_TRUE(longDone.tryAcquire(1, JOB_TIMEOUT_MSECS));
}
