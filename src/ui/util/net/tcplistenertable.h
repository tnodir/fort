#ifndef TCPLISTENERTABLE_H
#define TCPLISTENERTABLE_H

#include <QList>

#include "tcplistener.h"

// The system's table of the listening TCP sockets
class TcpListenerTable
{
public:
    // Of IPv4 and IPv6, false on error
    static bool read(QList<TcpListener> &list);
};

#endif // TCPLISTENERTABLE_H
