#ifndef DNSPROVIDER_H
#define DNSPROVIDER_H

#include <QList>
#include <QStringList>

// A DNS provider's upstream DNS over HTTPS (or HTTP/3) servers to choose in the options
struct DnsProvider
{
    // The providers of ":/dns/data/providers.json" with the servers valid in the build
    static QList<DnsProvider> readList();

    QString title;
    QStringList servers;
};

#endif // DNSPROVIDER_H
