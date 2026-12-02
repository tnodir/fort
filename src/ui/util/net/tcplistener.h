#ifndef TCPLISTENER_H
#define TCPLISTENER_H

#include <common/common_types.h>

#include <util/byteskey.h>

// A process's listening TCP socket
struct TcpListener : BytesKey<TcpListener>
{
    quint16 isIPv6 = 0; // not bool: no padding
    quint16 port = 0;
    quint32 pid = 0;
    ip_addr_t ip { .data = {} };
};

static_assert(sizeof(TcpListener) == 8 + sizeof(ip_addr_t), "TcpListener has padding");

#endif // TCPLISTENER_H
