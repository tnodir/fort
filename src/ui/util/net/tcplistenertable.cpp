#include "tcplistenertable.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include <iphlpapi.h>

namespace {

// The family's listening TCP sockets' table, empty on error
QByteArray tcpListenerTable(ULONG family)
{
    QByteArray buf;
    DWORD size = 0;
    DWORD res;

    // The table may grow between the calls
    do {
        buf.resize(size);
        res = GetExtendedTcpTable(
                buf.data(), &size, /*bOrder=*/FALSE, family, TCP_TABLE_OWNER_PID_LISTENER, 0);
    } while (res == ERROR_INSUFFICIENT_BUFFER);

    if (res != NO_ERROR) {
        buf.clear();
    }

    return buf;
}

void setListenerIp(TcpListener &listener, const MIB_TCPROW_OWNER_PID &row)
{
    listener.ip.v4 = ntohl(row.dwLocalAddr);
}

void setListenerIp(TcpListener &listener, const MIB_TCP6ROW_OWNER_PID &row)
{
    listener.isIPv6 = true;
    std::memcpy(&listener.ip.v6, row.ucLocalAddr, sizeof(ip6_addr_t));
}

template<class Table>
bool addListeners(QList<TcpListener> &list, ULONG family)
{
    const QByteArray buf = tcpListenerTable(family);
    if (buf.isEmpty())
        return false;

    const auto table = reinterpret_cast<const Table *>(buf.constData());

    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const auto &row = table->table[i];

        TcpListener listener;
        listener.port = ntohs(u_short(row.dwLocalPort));
        listener.pid = row.dwOwningPid;
        setListenerIp(listener, row);

        list.append(listener);
    }

    return true;
}

}

bool TcpListenerTable::read(QList<TcpListener> &list)
{
    return addListeners<MIB_TCPTABLE_OWNER_PID>(list, AF_INET)
            && addListeners<MIB_TCP6TABLE_OWNER_PID>(list, AF_INET6);
}
