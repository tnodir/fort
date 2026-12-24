#ifndef TCPTABLE_H
#define TCPTABLE_H

#include <QList>

#include "tcplistener.h"

// The system's tables of the TCP sockets, of IPv4 and IPv6
class TcpTable
{
public:
    // The listening sockets, false on error
    static bool readListeners(QList<TcpListener> &list);
};

#endif // TCPTABLE_H
