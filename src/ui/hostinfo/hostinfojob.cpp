#include "hostinfojob.h"

#include <util/net/netutil.h>
#include <util/worker/workerobject.h>

#include "hostinfomanager.h"

HostInfoJob::HostInfoJob(const QString &address) : WorkerJob(address) { }

void HostInfoJob::doJob(WorkerManager * /*manager*/)
{
    m_succeeded = NetUtil::getHostName(address(), m_hostName);
}

void HostInfoJob::reportResult(WorkerManager *manager)
{
    // A failed lookup keeps the old name
    if (!m_succeeded)
        return;

    emitFinished(static_cast<HostInfoManager *>(manager));
}

void HostInfoJob::emitFinished(HostInfoManager *manager)
{
    emit manager->lookupFinished(address(), m_hostName);
}
