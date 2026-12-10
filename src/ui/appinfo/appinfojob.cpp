#include "appinfojob.h"

#include <util/worker/workerobject.h>

#include "appinfo.h"
#include "appinfomanager.h"

AppInfoJob::AppInfoJob(const QString &appPath, bool urgent) : AppBaseJob(appPath), m_urgent(urgent)
{
}

void AppInfoJob::doJob(WorkerManager *manager)
{
    static_cast<AppInfoManager *>(manager)->loadAppInfo(
            appPath(), m_appInfo, /*trustModTime=*/!m_urgent);
}

void AppInfoJob::reportResult(WorkerManager *manager)
{
    emitFinished(static_cast<AppInfoManager *>(manager));
}

void AppInfoJob::emitFinished(AppInfoManager *manager)
{
    emit manager->lookupInfoFinished(appPath(), m_appInfo);

    if (m_urgent) {
        emit manager->lookupInfoUrgentFinished(appPath(), m_appInfo);
    }
}
