#ifndef DNSHTTPSBASERESOLVER_H
#define DNSHTTPSBASERESOLVER_H

#include "dnshttpsserver.h"
#include "dnsserversresolver.h"

// Sends the queries to the upstream servers by DNS over HTTPS (RFC 8484)
class DnsHttpsBaseResolver : public DnsServersResolver
{
    Q_OBJECT

public:
    explicit DnsHttpsBaseResolver(QObject *parent = nullptr);

    const QList<DnsHttpsServer> &servers() const { return m_servers; }
    void setServers(const QList<DnsHttpsServer> &servers);

    // The comma-separated URLs
    bool open(const QStringList &servers) override;

protected:
    QString serverName(int serverIndex) const override;

private:
    QList<DnsHttpsServer> m_servers;
};

#endif // DNSHTTPSBASERESOLVER_H
