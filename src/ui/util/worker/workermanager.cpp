#include "workermanager.h"

#include <QThreadPool>

#include "workerjob.h"
#include "workerobject.h"

WorkerManager::WorkerManager(QObject *parent) : QObject(parent) { }

WorkerManager::~WorkerManager()
{
    abortWorkers();
}

void WorkerManager::setupWorker()
{
    if (!checkNewWorkerNeeded())
        return;

    WorkerObject *worker = createWorker(); // autoDelete = true
    ++m_workersCount;
    ++m_activeWorkersCount;

    QThreadPool::globalInstance()->start(worker);
}

bool WorkerManager::checkNewWorkerNeeded() const
{
    if (m_activeWorkersCount == 0)
        return true;

    return m_activeWorkersCount < maxWorkersCount() && !m_jobQueue.isEmpty();
}

void WorkerManager::clearJobQueue()
{
    m_jobQueue.clear();
}

void WorkerManager::workerFinished()
{
    QMutexLocker locker(&m_mutex);

    --m_workersCount;

    if (m_workersCount == 0 && aborted()) {
        m_abortWaitCondition.wakeOne();
    }
}

WorkerObject *WorkerManager::createWorker()
{
    return new WorkerObject(this);
}

int WorkerManager::jobCount() const
{
    QMutexLocker locker(&m_mutex);

    return m_jobQueue.size();
}

bool WorkerManager::mergeJob(WorkerJobPtr job)
{
    if (!canMergeJobs() || m_jobQueue.isEmpty())
        return false;

    return m_jobQueue.last()->mergeJob(*job);
}

void WorkerManager::clear()
{
    QMutexLocker locker(&m_mutex);

    clearJobQueue();
}

void WorkerManager::abortWorkers()
{
    QMutexLocker locker(&m_mutex);

    clearJobQueue();

    m_aborted = true;

    m_jobWaitCondition.wakeAll();

    while (m_workersCount != 0) {
        m_abortWaitCondition.wait(&m_mutex);
    }
}

void WorkerManager::enqueueJob(WorkerJobPtr job)
{
    QMutexLocker locker(&m_mutex);

    if (aborted())
        return;

    setupWorker();

    if (mergeJob(job))
        return;

    m_jobQueue.enqueue(job);

    m_jobWaitCondition.wakeOne();
}

WorkerJobPtr WorkerManager::dequeueJob(unsigned long timeoutMsec)
{
    QMutexLocker locker(&m_mutex);

    while (!aborted() && m_jobQueue.isEmpty()) {
        if (!m_jobWaitCondition.wait(&m_mutex, timeoutMsec))
            break; // timed out
    }

    WorkerJobPtr job = takeJob();

    // The worker leaves: a job enqueued till its workerFinished() starts another one
    if (!job) {
        --m_activeWorkersCount;
    }

    return job;
}

void WorkerManager::runQueuedJobs()
{
    QMutexLocker locker(&m_mutex);

    for (;;) {
        WorkerJobPtr job = takeJob();
        if (!job)
            break;

        locker.unlock();

        job->doJob(this);
        job->reportResult(this);

        locker.relock();
    }
}

WorkerJobPtr WorkerManager::takeJob()
{
    return (aborted() || m_jobQueue.isEmpty()) ? nullptr : m_jobQueue.dequeue();
}
