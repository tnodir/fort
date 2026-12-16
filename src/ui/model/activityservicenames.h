#ifndef ACTIVITYSERVICENAMES_H
#define ACTIVITYSERVICENAMES_H

#include <QHash>
#include <QString>

struct ActivityProcRow;

// The running services' names of the svchost.exe processes: the services are enumerated only when
// a process unknown to the previous read appears
class ActivityServiceNames
{
public:
    void clear() { m_names.clear(); }

    void fill(QHash<quint32, ActivityProcRow> &procs);

private:
    QHash<quint32, QString> m_names; // of the previous read's svchost.exe processes by their PIDs
};

#endif // ACTIVITYSERVICENAMES_H
