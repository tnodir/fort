#include "dnsprovider.h"

#include <QLoggingCategory>
#include <QVariant>

#include <dns/dnshttpsserver.h>
#include <util/json/jsonutil.h>

namespace {

const QLoggingCategory LC("dns.provider");

}

QList<DnsProvider> DnsProvider::readList()
{
    QString errorString;
    const auto items = JsonUtil::fileToVariant(":/dns/data/providers.json", errorString).toList();
    if (!errorString.isEmpty()) {
        qCWarning(LC) << "DNS Providers: JSON error:" << errorString;
    }

    QList<DnsProvider> list;

    for (const auto &itemVar : items) {
        const QVariantMap map = itemVar.toMap();
        const QStringList servers = map["servers"].toStringList();

        // The providers' servers are URLs: of a protocol the build doesn't have (e.g. HTTP/3 in the
        // Windows 7 one) they are taken for plain addresses
        if (DnsHttpsServer::serverProtocol(servers.value(0)) == DnsHttpsServer::ProtocolPlain)
            continue;

        list.append(DnsProvider {
                .title = map["title"].toString(),
                .servers = servers,
        });
    }

    return list;
}
