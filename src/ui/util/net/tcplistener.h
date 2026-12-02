#ifndef TCPLISTENER_H
#define TCPLISTENER_H

#include <QHashFunctions>

#include <cstring>

#include <common/common_types.h>

// A process's listening TCP socket, compared and hashed by the bytes: the unused ones are zeroes
struct TcpListener
{
    friend bool operator==(const TcpListener &a, const TcpListener &b)
    {
        return std::memcmp(&a, &b, sizeof(TcpListener)) == 0;
    }

    friend size_t qHash(const TcpListener &key, size_t seed = 0)
    {
        return qHashBits(&key, sizeof(TcpListener), seed);
    }

    quint16 isIPv6 = 0; // not bool: no padding
    quint16 port = 0;
    quint32 pid = 0;
    ip_addr_t ip { .data = {} };
};

static_assert(sizeof(TcpListener) == 8 + sizeof(ip_addr_t), "TcpListener has padding");

#endif // TCPLISTENER_H
