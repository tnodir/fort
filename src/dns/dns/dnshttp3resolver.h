#ifndef DNSHTTP3RESOLVER_H
#define DNSHTTP3RESOLVER_H

#include "dnshttpsbaseresolver.h"

struct DnsHttp3Owner;

// Sends the queries to the DNS over HTTPS servers by WinHTTP: HTTP/3 only (Windows 11+)
class DnsHttp3Resolver : public DnsHttpsBaseResolver
{
    Q_OBJECT

public:
    explicit DnsHttp3Resolver(QObject *parent = nullptr);
    ~DnsHttp3Resolver() override;

    bool isSupported() const override;

    bool open(const QStringList &servers) override;

protected:
    void sendServerQuery(const DnsServersQueryPtr &query, int serverIndex) override;

private:
    bool openSession();

    void processResult(const DnsServersQueryPtr &query, int serverIndex, const QByteArray &response,
            const QString &error);

    friend struct DnsHttp3Owner;

private:
    // The session and the pending requests are called back after the resolver's deletion
    std::shared_ptr<DnsHttp3Owner> m_owner;
};

#endif // DNSHTTP3RESOLVER_H
