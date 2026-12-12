#ifndef DNSPLAINRESOLVER_H
#define DNSPLAINRESOLVER_H

#include <QHash>

#include "dnsresolver.h"

struct ares_channeldata;

struct DnsResolveContext;

// Sends the queries to the upstream servers by UDP and TCP: a c-ares channel, on its event thread
class DnsPlainResolver : public DnsResolver
{
    Q_OBJECT

public:
    explicit DnsPlainResolver(QObject *parent = nullptr);
    ~DnsPlainResolver() override;
    Q_DISABLE_COPY_MOVE(DnsPlainResolver)

    bool isOpened() const { return m_channel != nullptr; }

    // The channel has servers: the adapters' ones may be the loopback ones only, removed
    bool hasServers() const { return m_hasServers; }

    // The servers' addresses, empty for the adapters' DNS servers
    bool open(const QStringList &servers) override;
    void close();

    bool isOwnQuery(const DnsQuery &query) const override;

    // The channel's search domains: of the adapters' servers, as c-ares reads them from the system
    // and re-reads on the network's changes
    QStringList searchDomains() const;

    void resolve(const DnsRequest &request) override;

signals:
    void hasServersChanged();

private:
    bool initChannel();
    bool setServers(const QStringList &servers);

    // The adapters' loopback servers would send the queries back to the forwarder
    void removeLoopbackServers();

    void removePendingQuery(const DnsResolveContext *context);

    // Called on the c-ares thread
    static void onResolved(void *arg, int status, const ares_dns_record *record);

private:
    bool m_systemServers = false;
    bool m_hasServers = true;

    // The generation of the channel's servers, when their loopback ones were removed
    size_t m_serversGeneration = 0;

    ares_channeldata *m_channel = nullptr;

    // The sent queries by their ids
    QHash<quint16, const DnsResolveContext *> m_pendingQueries;
};

#endif // DNSPLAINRESOLVER_H
