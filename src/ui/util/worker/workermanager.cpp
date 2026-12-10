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

// The urgent jobs don't wait for the other workers' long jobs
void WorkerManager::setupUrgentWorker()
{
    if (m_urgentWorker)
        return;

    m_urgentWorker = createWorker(); // autoDelete = true
    m_urgentWorker->setUrgentOnly(true);
    ++m_workersCount;

    QThreadPool::globalInstance()->start(m_urgentWorker);
}

bool WorkerManager::checkNewWorkerNeeded() const
{
    if (m_activeWorkersCount == 0)
        return true;

    return m_activeWorkersCount < maxWorkersCount() && !m_jobQueue.isEmpty();
}

bool WorkerManager::hasJob(bool urgentOnly) const
{
    return !m_urgentJobQueue.isEmpty() || (!urgentOnly && !m_jobQueue.isEmpty());
}

WorkerJobPtr WorkerManager::takeJob(bool urgentOnly)
{
    if (aborted())
        return nullptr;

    if (!m_urgentJobQueue.isEmpty()) {
        return m_urgentJobQueue.dequeue();
    }

    if (urgentOnly || m_jobQueue.isEmpty())
        return nullptr;

    return m_jobQueue.dequeue();
}

void WorkerManager::workerLeft(bool urgentOnly)
{
    if (urgentOnly) {
        m_urgentWorker = nullptr;
    } else {
        --m_activeWorkersCount;
    }
}

void WorkerManager::clearJobQueue()
{
    m_jobQueue.clear();
    m_urgentJobQueue.clear();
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

void WorkerManager::addJob(WorkerJobPtr job, bool urgent)
{
    QMutexLocker locker(&m_mutex);

    if (aborted())
        return;

    if (urgent) {
        setupUrgentWorker();

        m_urgentJobQueue.enqueue(job);

        // An idle other worker may take it too
        m_urgentJobWaitCondition.wakeOne();
    } else {
        setupWorker();

        if (mergeJob(job))
            return;

        m_jobQueue.enqueue(job);
    }

    m_jobWaitCondition.wakeOne();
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
    m_urgentJobWaitCondition.wakeAll();

    while (m_workersCount != 0) {
        m_abortWaitCondition.wait(&m_mutex);
    }
}

void WorkerManager::enqueueJob(WorkerJobPtr job)
{
    addJob(job, /*urgent=*/false);
}

// Before the other jobs, after the earlier urgent ones; by its own worker if the others are busy
void WorkerManager::enqueueUrgentJob(WorkerJobPtr job)
{
    addJob(job, /*urgent=*/true);
}

WorkerJobPtr WorkerManager::dequeueJob(unsigned long timeoutMsec, bool urgentOnly)
{
    QMutexLocker locker(&m_mutex);

    QWaitCondition &jobWaitCondition = urgentOnly ? m_urgentJobWaitCondition : m_jobWaitCondition;

    while (!aborted() && !hasJob(urgentOnly)) {
        if (!jobWaitCondition.wait(&m_mutex, timeoutMsec))
            break; // timed out
    }

    WorkerJobPtr job = takeJob(urgentOnly);

    // The worker leaves: a job enqueued till its workerFinished() starts another one
    if (!job) {
        workerLeft(urgentOnly);
    }

    return job;
}

void WorkerManager::runQueuedJobs()
{
    QMutexLocker locker(&m_mutex);

    for (;;) {
        WorkerJobPtr job = takeJob(/*urgentOnly=*/false);
        if (!job)
            break;

        locker.unlock();

        job->doJob(this);
        job->reportResult(this);

        locker.relock();
    }
}
