#ifndef ACTIVITYLISTENS_H
#define ACTIVITYLISTENS_H

#include <QHash>
#include <QList>

#include <util/net/tcplistener.h>

// A new listening socket with its row's id
struct ActivityListen
{
    TcpListener listener;
    quint64 id = 0;
};

// A poll's changes of the listening sockets
struct ActivityListensChanges
{
    bool isEmpty() const { return closedIds.isEmpty() && newListens.isEmpty(); }

    QList<quint64> closedIds; // the closed sockets' rows
    QList<ActivityListen> newListens;

    QHash<TcpListener, quint64> listens; // the poll's sockets with their rows' ids
};

// The polled listening sockets with their rows' ids
class ActivityListens
{
public:
    // Compares the poll with the written one: the new sockets get the rows' ids of the master's
    // own counter
    ActivityListensChanges compare(const QList<TcpListener> &listeners);

    // The poll's changes are written
    void setListens(const QHash<TcpListener, quint64> &listens) { m_listens = listens; }

    // The process's exit is written: its sockets are forgotten by the commit
    void removeProc(quint32 pid) { m_removedPids.append(pid); }

    void commitRemovedProcs();
    void rollbackRemovedProcs() { m_removedPids.clear(); }

    void clear();

private:
    quint64 m_lastId = 0;

    QHash<TcpListener, quint64> m_listens; // the written rows' ids

    QList<quint32> m_removedPids;
};

#endif // ACTIVITYLISTENS_H
