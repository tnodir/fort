#ifndef UDPTABLE_H
#define UDPTABLE_H

#include <QObject>

#include <common/common_types.h>

// The system's tables of the UDP sockets, of IPv4 and IPv6
class UdpTable
{
public:
    // Of the socket bound to the port of the address, else of all addresses; 0 if not found
    static quint32 processId(const ip_addr_t &ip, bool isIPv6, quint16 port);
};

#endif // UDPTABLE_H
