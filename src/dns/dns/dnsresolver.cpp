#include "dnsresolver.h"

#include "dnshttpsresolver.h"
#include "dnsplainresolver.h"

#if !defined(FORT_WIN7_COMPAT)
#    include "dnshttp3resolver.h"
#endif

DnsResolver::DnsResolver(QObject *parent) : QObject(parent) { }

std::unique_ptr<DnsResolver> DnsResolver::create(const QStringList &servers)
{
    if (DnsHttpsServer::isMixedServers(servers))
        return nullptr;

    switch (DnsHttpsServer::serverProtocol(servers.value(0))) {
    case DnsHttpsServer::ProtocolHttps:
        return std::make_unique<DnsHttpsResolver>();
#if !defined(FORT_WIN7_COMPAT)
    case DnsHttpsServer::ProtocolHttp3:
        return std::make_unique<DnsHttp3Resolver>();
#endif
    default:
        return std::make_unique<DnsPlainResolver>();
    }
}
