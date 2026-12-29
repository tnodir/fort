#include "dnsclientprocess.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <dns/dnsrequest.h>

#include <util/net/netutil.h>
#include <util/net/tcptable.h>
#include <util/net/udptable.h>
#include <util/service/servicehandle.h>

namespace {

quint32 udpProcessId(const DnsClient &client)
{
    bool isIPv6 = false;
    const ip_addr_t ip = NetUtil::hostAddressToIp(client.address, isIPv6);

    return UdpTable::processId(ip, isIPv6, client.port);
}

quint32 tcpProcessId(const DnsClient &client)
{
    const QAbstractSocket *socket = client.socket;
    if (!socket)
        return 0;

    bool isIPv6 = false;
    const ip_addr_t ip = NetUtil::hostAddressToIp(client.address, isIPv6);
    const ip_addr_t listenerIp = NetUtil::hostAddressToIp(socket->localAddress(), isIPv6);

    TcpConn conn(isIPv6);
    conn.setLocal(ip, client.port);
    conn.setRemote(listenerIp, socket->localPort());

    return TcpTable::processId(conn);
}

// 0, if the DNS Client is stopped
quint32 dnscacheProcessId()
{
    ServiceHandle svc(L"Dnscache", SC_MANAGER_CONNECT, SERVICE_QUERY_STATUS);

    return svc.queryProcessId();
}

}

quint32 DnsClientProcess::processId(const DnsClient &client)
{
    const quint32 pid = client.tcp ? tcpProcessId(client) : udpProcessId(client);
    if (pid == 0)
        return 0;

    return (pid != dnscacheProcessId()) ? pid : 0;
}
