#ifndef TCPTABLE_H
#define TCPTABLE_H

#include <QList>
#include <QSet>

#include "tcpconn.h"
#include "tcplistener.h"

// The system's tables of the TCP sockets, of IPv4 and IPv6
class TcpTable
{
public:
    // The listening sockets, false on error
    static bool readListeners(QList<TcpListener> &list);

    // The opened connections, false on error
    static bool readConns(QSet<TcpConn> &conns);
};

#endif // TCPTABLE_H
