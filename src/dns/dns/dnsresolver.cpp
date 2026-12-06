#include "dnsresolver.h"

#include "dnshttpsresolver.h"
#include "dnsplainresolver.h"

DnsResolver::DnsResolver(QObject *parent) : QObject(parent) { }

std::unique_ptr<DnsResolver> DnsResolver::create(const QStringList &servers)
{
    if (DnsHttpsServer::isMixedServers(servers))
        return nullptr;

    switch (DnsHttpsServer::serverProtocol(servers.value(0))) {
    case DnsHttpsServer::ProtocolHttps:
        return std::make_unique<DnsHttpsResolver>();
    default:
        return std::make_unique<DnsPlainResolver>();
    }
}
