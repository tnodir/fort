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

    // Whether the process listens on the port of the address, or of all addresses
    static bool isProcessListening(quint32 pid, const ip_addr_t &ip, bool isIPv6, quint16 port);

    // The opened connections, false on error
    static bool readConns(QSet<TcpConn> &conns);

    // Of the opened connection's local side, 0 if not found
    static quint32 processId(const TcpConn &conn);
};

#endif // TCPTABLE_H
