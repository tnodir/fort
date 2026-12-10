#ifndef WORKERMANAGER_H
#define WORKERMANAGER_H

#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QRunnable>
#include <QVariant>
#include <QWaitCondition>

#include <util/classhelpers.h>

#include "worker_types.h"

class WorkerManager : public QObject
{
    Q_OBJECT

public:
    explicit WorkerManager(QObject *parent = nullptr);
    ~WorkerManager() override;
    CLASS_DELETE_COPY_MOVE(WorkerManager)

    bool aborted() const { return m_aborted; }

    int maxWorkersCount() const { return m_maxWorkersCount; }
    void setMaxWorkersCount(int v) { m_maxWorkersCount = v; }

    virtual QString workerName() const { return QString(); }

public slots:
    void clear();
    void abortWorkers();

    void enqueueJob(WorkerJobPtr job);
    void enqueueUrgentJob(WorkerJobPtr job);
    WorkerJobPtr dequeueJob(unsigned long timeoutMsec, bool urgentOnly);

    void runQueuedJobs();

    void workerFinished();

protected:
    virtual WorkerObject *createWorker();
    virtual bool canMergeJobs() const { return false; }

    int jobCount() const;

    bool mergeJob(WorkerJobPtr job);

private:
    void addJob(WorkerJobPtr job, bool urgent);

    void setupWorker();
    void setupUrgentWorker();

    bool checkNewWorkerNeeded() const;

    bool hasJob(bool urgentOnly) const;
    WorkerJobPtr takeJob(bool urgentOnly);

    void workerLeft(bool urgentOnly);

    void clearJobQueue();

private:
    volatile bool m_aborted = false;

    int m_maxWorkersCount = 0;
    int m_workersCount = 0; // till workerFinished()
    int m_activeWorkersCount = 0; // till the worker leaves in dequeueJob(), but the urgent one

    WorkerObject *m_urgentWorker = nullptr; // runs the urgent jobs only, beside the others

    QQueue<WorkerJobPtr> m_jobQueue;
    QQueue<WorkerJobPtr> m_urgentJobQueue;

    mutable QMutex m_mutex;
    QWaitCondition m_jobWaitCondition;
    QWaitCondition m_urgentJobWaitCondition;
    QWaitCondition m_abortWaitCondition;
};

#endif // WORKERMANAGER_H
