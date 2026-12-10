#include "deleteflowconnsjob.h"

#include <sqlite/dbutil.h>
#include <sqlite/sqlitestmt.h>

#include "statsql.h"

DeleteFlowConnsJob::DeleteFlowConnsJob(const QVector<quint64> &flowIds) :
    DeleteConnIdsJob({}), m_flowIds(flowIds)
{
}

bool DeleteFlowConnsJob::processMerge(const StatConnBaseJob &statJob)
{
    const auto &job = static_cast<const DeleteFlowConnsJob &>(statJob);

    m_flowIds.append(job.flowIds());

    return true;
}

void DeleteFlowConnsJob::deleteConns()
{
    QVector<qint64> connIds;

    for (const quint64 flowId : std::as_const(m_flowIds)) {
        connIds.append(DbUtil::stepIds(getIdStmt(StatSql::sqlDeleteFlowConns, qint64(flowId))));
    }

    setConnIds(connIds);
}
