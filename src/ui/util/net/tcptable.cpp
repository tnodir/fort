#include "tcptable.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include <iphlpapi.h>

#include <algorithm>

namespace {

bool isIpEqual(const ip_addr_t &a, const ip_addr_t &b, bool isIPv6)
{
    return isIPv6 ? memcmp(&a.v6, &b.v6, sizeof(ip6_addr_t)) == 0 : a.v4 == b.v4;
}

bool isAnyIp(const TcpListener &listener)
{
    return isIpEqual(listener.ip, ip_addr_t { .data = {} }, listener.isIPv6);
}

// The family's TCP sockets' table, empty on error
QByteArray tcpTable(ULONG family, TCP_TABLE_CLASS tableClass)
{
    QByteArray buf;
    DWORD size = 0;
    DWORD res;

    // The table may grow between the calls
    do {
        buf.resize(size);
        res = GetExtendedTcpTable(buf.data(), &size, /*bOrder=*/FALSE, family, tableClass, 0);
    } while (res == ERROR_INSUFFICIENT_BUFFER);

    if (res != NO_ERROR) {
        buf.clear();
    }

    return buf;
}

ip_addr_t addrToIp(DWORD addr)
{
    ip_addr_t ip { .data = {} };
    ip.v4 = ntohl(addr);
    return ip;
}

ip_addr_t addrToIp(const UCHAR *addr)
{
    ip_addr_t ip { .data = {} };
    std::memcpy(&ip.v6, addr, sizeof(ip6_addr_t));
    return ip;
}

ip_addr_t rowLocalIp(const MIB_TCPROW_OWNER_PID &row)
{
    return addrToIp(row.dwLocalAddr);
}

ip_addr_t rowLocalIp(const MIB_TCP6ROW_OWNER_PID &row)
{
    return addrToIp(row.ucLocalAddr);
}

ip_addr_t rowRemoteIp(const MIB_TCPROW_OWNER_PID &row)
{
    return addrToIp(row.dwRemoteAddr);
}

ip_addr_t rowRemoteIp(const MIB_TCP6ROW_OWNER_PID &row)
{
    return addrToIp(row.ucRemoteAddr);
}

quint16 rowPort(DWORD port)
{
    return ntohs(u_short(port));
}

template<class Table, class RowFunc>
bool walkFamilyRows(ULONG family, TCP_TABLE_CLASS tableClass, const RowFunc &func)
{
    const QByteArray buf = tcpTable(family, tableClass);
    if (buf.isEmpty())
        return false;

    const auto table = reinterpret_cast<const Table *>(buf.constData());

    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        func(table->table[i], /*isIPv6=*/family == AF_INET6);
    }

    return true;
}

template<class RowFunc>
bool walkRows(TCP_TABLE_CLASS tableClass, const RowFunc &func)
{
    return walkFamilyRows<MIB_TCPTABLE_OWNER_PID>(AF_INET, tableClass, func)
            && walkFamilyRows<MIB_TCP6TABLE_OWNER_PID>(AF_INET6, tableClass, func);
}

// The closed connection's addresses are kept for a while
bool isStateOpened(DWORD state)
{
    switch (state) {
    case MIB_TCP_STATE_CLOSED:
    case MIB_TCP_STATE_TIME_WAIT:
    case MIB_TCP_STATE_DELETE_TCB:
        return false;
    default:
        return true;
    }
}

}

bool TcpTable::readListeners(QList<TcpListener> &list)
{
    return walkRows(TCP_TABLE_OWNER_PID_LISTENER, [&](const auto &row, bool isIPv6) {
        TcpListener listener;
        listener.isIPv6 = isIPv6;
        listener.port = rowPort(row.dwLocalPort);
        listener.pid = row.dwOwningPid;
        listener.ip = rowLocalIp(row);

        list.append(listener);
    });
}

bool TcpTable::isProcessListening(quint32 pid, const ip_addr_t &ip, bool isIPv6, quint16 port)
{
    QList<TcpListener> list;
    if (!readListeners(list))
        return false;

    return std::any_of(list.cbegin(), list.cend(), [&](const TcpListener &listener) {
        if (listener.pid != pid || listener.port != port)
            return false;

        // The IPv6 one of all addresses may take IPv4 too
        const bool isAny = isAnyIp(listener) && (listener.isIPv6 || !isIPv6);

        return isAny || (bool(listener.isIPv6) == isIPv6 && isIpEqual(listener.ip, ip, isIPv6));
    });
}

bool TcpTable::readConns(QSet<TcpConn> &conns)
{
    return walkRows(TCP_TABLE_OWNER_PID_CONNECTIONS, [&](const auto &row, bool isIPv6) {
        if (!isStateOpened(row.dwState))
            return;

        TcpConn conn(isIPv6);
        conn.setLocal(rowLocalIp(row), rowPort(row.dwLocalPort));
        conn.setRemote(rowRemoteIp(row), rowPort(row.dwRemotePort));

        conns.insert(conn);
    });
}
