#include "apphashjob.h"

#include <util/worker/workerobject.h>

#include "appinfomanager.h"

void AppHashJob::doJob(WorkerManager *manager)
{
    loadContentHash(static_cast<AppInfoManager *>(manager));
}

void AppHashJob::reportResult(WorkerManager *manager)
{
    emitFinished(static_cast<AppInfoManager *>(manager));
}

void AppHashJob::loadContentHash(AppInfoManager *manager)
{
    m_infoChanged = manager->loadContentHash(appPath(), m_appInfo);
}

void AppHashJob::emitFinished(AppInfoManager *manager)
{
    // The file is read again: the shown info is of its former content
    if (m_infoChanged) {
        emit manager->lookupInfoFinished(appPath(), m_appInfo, /*withSign=*/false);
    }

    emit manager->lookupContentHashFinished(appPath(), m_appInfo.contentHash);
}
