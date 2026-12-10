#ifndef DELETEFLOWCONNSJOB_H
#define DELETEFLOWCONNSJOB_H

#include "deleteconnidsjob.h"

/* Deletes the connections by their flows' ids */
class DeleteFlowConnsJob : public DeleteConnIdsJob
{
public:
    explicit DeleteFlowConnsJob(const QVector<quint64> &flowIds);

    const QVector<quint64> &flowIds() const { return m_flowIds; }

    StatConnJobType jobType() const override { return JobTypeDeleteFlowConns; }

protected:
    bool processMerge(const StatConnBaseJob &statJob) override;

    void deleteConns() override;

private:
    QVector<quint64> m_flowIds;
};

#endif // DELETEFLOWCONNSJOB_H
