#ifndef WORKER_TYPES_H
#define WORKER_TYPES_H

#include <QSharedPointer>

class WorkerJob;
class WorkerObject;
class WorkerManager;

using WorkerJobPtr = QSharedPointer<WorkerJob>;

inline constexpr unsigned long WORKER_TIMEOUT_MSEC = 5000;

#endif // WORKER_TYPES_H
