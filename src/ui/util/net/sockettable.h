#ifndef SOCKETTABLE_H
#define SOCKETTABLE_H

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include <iphlpapi.h>

#include <QByteArray>

#include <cstring>

#include <common/common_types.h>

// The common part of the system's tables of the TCP and UDP sockets, for their .cpp files only
class SocketTable
{
public:
    static bool isIpEqual(const ip_addr_t &a, const ip_addr_t &b, bool isIPv6)
    {
        return isIPv6 ? std::memcmp(&a.v6, &b.v6, sizeof(ip6_addr_t)) == 0 : a.v4 == b.v4;
    }

    static bool isAnyIp(const ip_addr_t &ip, bool isIPv6)
    {
        return isIpEqual(ip, ip_addr_t { .data = {} }, isIPv6);
    }

    static ip_addr_t addrToIp(DWORD addr)
    {
        ip_addr_t ip { .data = {} };
        ip.v4 = ntohl(addr);
        return ip;
    }

    static ip_addr_t addrToIp(const UCHAR *addr)
    {
        ip_addr_t ip { .data = {} };
        std::memcpy(&ip.v6, addr, sizeof(ip6_addr_t));
        return ip;
    }

    static quint16 rowPort(DWORD port) { return ntohs(u_short(port)); }

    // By the table's readFunc(buffer, &size), false on error
    template<class Table, class ReadFunc, class RowFunc>
    static bool walkRows(const ReadFunc &readFunc, const RowFunc &func)
    {
        const QByteArray buf = readTable(readFunc);
        if (buf.isEmpty())
            return false;

        const auto table = reinterpret_cast<const Table *>(buf.constData());

        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            func(table->table[i]);
        }

        return true;
    }

private:
    // Empty on error
    template<class ReadFunc>
    static QByteArray readTable(const ReadFunc &readFunc)
    {
        QByteArray buf;
        DWORD size = 0;
        DWORD res;

        // The table may grow between the calls
        do {
            buf.resize(size);
            res = readFunc(buf.data(), &size);
        } while (res == ERROR_INSUFFICIENT_BUFFER);

        if (res != NO_ERROR) {
            buf.clear();
        }

        return buf;
    }
};

#endif // SOCKETTABLE_H
