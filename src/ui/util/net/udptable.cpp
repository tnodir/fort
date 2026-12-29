#include "udptable.h"

#include "sockettable.h"

namespace {

ip_addr_t rowLocalIp(const MIB_UDPROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.dwLocalAddr);
}

ip_addr_t rowLocalIp(const MIB_UDP6ROW_OWNER_PID &row)
{
    return SocketTable::addrToIp(row.ucLocalAddr);
}

template<class Table, class RowFunc>
bool walkFamilyRows(ULONG family, const RowFunc &func)
{
    return SocketTable::walkRows<Table>(
            [&](void *table, DWORD *size) {
                return GetExtendedUdpTable(
                        table, size, /*bOrder=*/FALSE, family, UDP_TABLE_OWNER_PID, /*Reserved=*/0);
            },
            func);
}

}

quint32 UdpTable::processId(const ip_addr_t &ip, bool isIPv6, quint16 port)
{
    quint32 addressPid = 0;
    quint32 anyPid = 0;

    const auto checkRow = [&](const auto &row) {
        if (SocketTable::rowPort(row.dwLocalPort) != port)
            return;

        const ip_addr_t rowIp = rowLocalIp(row);

        if (SocketTable::isIpEqual(rowIp, ip, isIPv6)) {
            addressPid = row.dwOwningPid;
        } else if (SocketTable::isAnyIp(rowIp, isIPv6)) {
            anyPid = row.dwOwningPid;
        }
    };

    // A dual-stack socket is in the IPv4 table too
    if (isIPv6) {
        walkFamilyRows<MIB_UDP6TABLE_OWNER_PID>(AF_INET6, checkRow);
    } else {
        walkFamilyRows<MIB_UDPTABLE_OWNER_PID>(AF_INET, checkRow);
    }

    return (addressPid != 0) ? addressPid : anyPid;
}
