#include "appinfojob.h"

#include <util/worker/workerobject.h>

#include "appinfo.h"
#include "appinfomanager.h"

AppInfoJob::AppInfoJob(
        AppInfoManager *manager, const QString &appPath, bool withSign, bool urgent) :
    AppBaseJob(appPath), m_withSign(withSign), m_urgent(urgent), m_manager(manager)
{
}

void AppInfoJob::doJob(WorkerManager * /*manager*/)
{
    m_infoChanged =
            m_manager->loadAppInfo(appPath(), m_appInfo, m_withSign, /*trustCache=*/!m_urgent);
}

void AppInfoJob::reportResult(WorkerManager * /*manager*/)
{
    // The file checks' lookups tell the clients only the changed info: their caches are fresh
    if (!m_urgent || m_infoChanged) {
        emit m_manager->lookupInfoFinished(appPath(), m_appInfo, m_withSign);
    }

    if (m_urgent) {
        emit m_manager->lookupInfoUrgentFinished(appPath(), m_appInfo);
    }
}
