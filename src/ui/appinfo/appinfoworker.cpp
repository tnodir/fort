#include "appinfoworker.h"

#include "appinfoutil.h"

AppInfoWorker::AppInfoWorker(WorkerManager *manager) : WorkerObject(manager) { }

void AppInfoWorker::run()
{
    AppInfoUtil::initThread();

    WorkerObject::run();

    AppInfoUtil::doneThread();
}
