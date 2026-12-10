#include "appinfojob.h"

#include <util/worker/workerobject.h>

#include "appinfo.h"
#include "appinfomanager.h"

AppInfoJob::AppInfoJob(const QString &appPath) : AppBaseJob(appPath) { }

void AppInfoJob::doJob(WorkerManager *manager)
{
    static_cast<AppInfoManager *>(manager)->loadAppInfo(appPath(), m_appInfo);
}

void AppInfoJob::reportResult(WorkerManager *manager)
{
    emitFinished(static_cast<AppInfoManager *>(manager));
}

    if (loadedFromDb && m_appInfo.checkFileModified(appPath())) {
void AppInfoJob::emitFinished(AppInfoManager *manager)
{
    emit manager->lookupInfoFinished(appPath(), m_appInfo);
}
