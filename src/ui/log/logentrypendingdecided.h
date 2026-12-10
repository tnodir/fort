#ifndef LOGENTRYPENDINGDECIDED_H
#define LOGENTRYPENDINGDECIDED_H

#include "logentry.h"

/* The asked connection decided by the driver itself: no longer pending */
class LogEntryPendingDecided : public LogEntry
{
public:
    explicit LogEntryPendingDecided(quint64 flowId = 0) : m_flowId(flowId) { }

    FortLogType type() const override { return FORT_LOG_TYPE_PENDING_DECIDED; }

    quint64 flowId() const { return m_flowId; }
    void setFlowId(quint64 flowId) { m_flowId = flowId; }

private:
    quint64 m_flowId = 0;
};

#endif // LOGENTRYPENDINGDECIDED_H
