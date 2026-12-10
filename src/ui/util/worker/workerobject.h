#ifndef WORKEROBJECT_H
#define WORKEROBJECT_H

#include <QObject>
#include <QRunnable>
#include <QThread>

#include "worker_types.h"

class WorkerObject : public QRunnable
{
public:
    explicit WorkerObject(WorkerManager *manager);

    WorkerManager *manager() const { return m_manager; }

    bool urgentOnly() const { return m_urgentOnly; }
    void setUrgentOnly(bool v) { m_urgentOnly = v; }

    virtual QThread::Priority priority() const { return QThread::NormalPriority; }

    virtual QString workerName() const;

    void run() override;

protected:
    void doJobs(unsigned long timeoutMsec = WORKER_TIMEOUT_MSEC);

    virtual void doJob(WorkerJob &job);

private:
    bool m_urgentOnly = false; // runs the manager's urgent jobs only

    WorkerManager *m_manager = nullptr;
};

#endif // WORKEROBJECT_H
