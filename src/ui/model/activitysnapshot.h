#ifndef ACTIVITYSNAPSHOT_H
#define ACTIVITYSNAPSHOT_H

#include <QHash>
#include <QString>

#include <activity/activity_types.h>
#include <common/common_types.h>
#include <util/conf/conn.h>

class TextMatcher;

struct ActivityProcRow
{
    quint32 pid = 0;
    quint32 parentPid = 0; // 0 - unknown
    qint64 appId = 0; // 0 - unknown Program
    QString path;
    QString parentPath; // empty - unknown
    QString serviceNames; // the running services of a svchost.exe process, not of the DB

    ActivityAppKey appKey() const { return ActivityAppKey::of(appId, path); }

    bool operator==(const ActivityProcRow &o) const = default;
};

struct ActivityTraf
{
    qint64 inBytes = 0;
    qint64 outBytes = 0;
    qint64 inSpeed = 0; // bytes per second
    qint64 outSpeed = 0;

    bool operator==(const ActivityTraf &o) const = default;

    ActivityTraf &operator+=(const ActivityTraf &o)
    {
        inBytes += o.inBytes;
        outBytes += o.outBytes;
        inSpeed += o.inSpeed;
        outSpeed += o.outSpeed;
        return *this;
    }
};

// The ids of the flows and of the listening sockets are of different counters. A flow's row is
// under its process: a CONN logged by another process makes it a new row, and the listening
// sockets' ids restart with the master.
struct ActivityFlowKey
{
    bool listen = false;
    quint32 pid = 0;
    quint64 id = 0;

    bool operator==(const ActivityFlowKey &o) const = default;
};

inline size_t qHash(const ActivityFlowKey &key, size_t seed = 0)
{
    return qHashMulti(seed, key.listen, key.pid, key.id);
}

// An allowed flow or a listening TCP socket: its process's path is of the process's row, not in
// appPath
struct ActivityFlowRow : Conn
{
    bool listen = false; // the TCP socket listens: no remote address and traffic

    quint64 id = 0; // of the flow or of the listening socket
    ActivityTraf traf;

    ActivityFlowKey key() const { return { .listen = listen, .pid = pid, .id = id }; }
};

// The sums of the flows
struct ActivityTotals
{
    int flowCount = 0;
    ActivityTraf traf;

    bool operator==(const ActivityTotals &o) const = default;

    ActivityTotals &operator+=(const ActivityTotals &o)
    {
        flowCount += o.flowCount;
        traf += o.traf;
        return *this;
    }
};

// The Activity DB's rows of one commit
struct ActivitySnapshot
{
    QHash<quint32, ActivityProcRow> procs;
    QHash<ActivityFlowKey, ActivityFlowRow> flows;

    // All the processes or only the ones with flows
    bool read(bool allProcs);

    // The programs are matched by their processes' paths
    void removeUnmatchedFlows(const TextMatcher &textMatcher);
};

// A shown process
struct ActivityShownProc
{
    ActivityAppKey appKey;
    ActivityProcRow row;
    ActivityTotals totals;
};

// The Programs (with the grouping only) and processes to show
struct ActivityShown
{
    QHash<ActivityAppKey, ActivityTotals> apps;
    QHash<quint32, ActivityShownProc> procs;

    static ActivityShown build(const ActivitySnapshot &snapshot, bool groupByApps);

    // Keeps the processes with the snapshot's flows, the ones without flows matched by their
    // paths and PIDs, and their Programs
    void removeUnmatchedProcs(const ActivitySnapshot &snapshot, const TextMatcher &textMatcher);
};

#endif // ACTIVITYSNAPSHOT_H
