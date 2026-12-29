#include "tcptable.h"

#include <algorithm>

#include "sockettable.h"

namespace {

ip_addr_t rowLocalIp(const MIB_TCPROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.dwLocalAddr);
}

ip_addr_t rowLocalIp(const MIB_TCP6ROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.ucLocalAddr);
}

ip_addr_t rowRemoteIp(const MIB_TCPROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.dwRemoteAddr);
}

ip_addr_t rowRemoteIp(const MIB_TCP6ROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.ucRemoteAddr);
}

template<class Table, class RowFunc>
bool walkFamilyRows(ULONG family, TCP_TABLE_CLASS tableClass, const RowFunc &func)
{
    return SocketTable::walkRows<Table>(
            [&](void *table, DWORD *size) {
                return GetExtendedTcpTable(
                        table, size, /*bOrder=*/FALSE, family, tableClass, /*Reserved=*/0);
            },
            [&](const auto &row) { func(row, /*isIPv6=*/family == AF_INET6); });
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

// The opened ones
template<class ConnFunc>
bool walkConns(const ConnFunc &func)
{
    return walkRows(TCP_TABLE_OWNER_PID_CONNECTIONS, [&](const auto &row, bool isIPv6) {
        if (!isStateOpened(row.dwState))
            return;

        TcpConn conn(isIPv6);
        conn.setLocal(rowLocalIp(row), SocketTable::rowPort(row.dwLocalPort));
        conn.setRemote(rowRemoteIp(row), SocketTable::rowPort(row.dwRemotePort));

        func(conn, row.dwOwningPid);
    });
}

}

bool TcpTable::readListeners(QList<TcpListener> &list)
{
    return walkRows(TCP_TABLE_OWNER_PID_LISTENER, [&](const auto &row, bool isIPv6) {
        TcpListener listener;
        listener.isIPv6 = isIPv6;
        listener.port = SocketTable::rowPort(row.dwLocalPort);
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
        const bool isAny =
                SocketTable::isAnyIp(listener.ip, listener.isIPv6) && (listener.isIPv6 || !isIPv6);

        return isAny
                || (bool(listener.isIPv6) == isIPv6
                        && SocketTable::isIpEqual(listener.ip, ip, isIPv6));
    });
}

bool TcpTable::readConns(QSet<TcpConn> &conns)
{
    return walkConns([&](const TcpConn &conn, quint32 /*pid*/) { conns.insert(conn); });
}

quint32 TcpTable::processId(const TcpConn &conn)
{
    quint32 processId = 0;

    walkConns([&](const TcpConn &c, quint32 pid) {
        if (c == conn) {
            processId = pid;
        }
    });

    return processId;
}
