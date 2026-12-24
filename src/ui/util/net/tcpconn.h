#ifndef TCPCONN_H
#define TCPCONN_H

#include <common/common_types.h>

#include <util/byteskey.h>

// A TCP connection's addresses
struct TcpConn : BytesKey<TcpConn>
{
    explicit TcpConn(bool isIPv6) : isIPv6(isIPv6) { }

    void setLocal(const ip_addr_t &ip, quint16 port)
    {
        setIp(localIp, ip);
        localPort = port;
    }

    void setRemote(const ip_addr_t &ip, quint16 port)
    {
        setIp(remoteIp, ip);
        remotePort = port;
    }

    quint16 localPort = 0;
    quint16 remotePort = 0;
    quint32 isIPv6 = 0; // not bool: no padding
    ip_addr_t localIp { .data = {} };
    ip_addr_t remoteIp { .data = {} };

private:
    void setIp(ip_addr_t &to, const ip_addr_t &ip) const
    {
        if (isIPv6) {
            to.v6 = ip.v6;
        } else {
            to.v4 = ip.v4;
        }
    }
};

static_assert(sizeof(TcpConn) == 8 + 2 * sizeof(ip_addr_t), "TcpConn has padding");

#endif // TCPCONN_H
