#include "dnshttpsbaseresolver.h"

#include <QLoggingCategory>

namespace {

const QLoggingCategory LC("dns.httpsResolver");

}

DnsHttpsBaseResolver::DnsHttpsBaseResolver(QObject *parent) : DnsServersResolver(parent) { }

void DnsHttpsBaseResolver::setServers(const QList<DnsHttpsServer> &servers)
{
    m_servers = servers;

    setServersCount(int(servers.size()));
}

bool DnsHttpsBaseResolver::open(const QStringList &servers)
{
    setServers(DnsHttpsServer::parseServers(servers));

    if (m_servers.isEmpty()) {
        qCWarning(LC) << "Servers error:" << servers;
        return false;
    }

    return true;
}

QString DnsHttpsBaseResolver::serverName(int serverIndex) const
{
    return m_servers.at(serverIndex).url().host();
}
