#ifndef DNSPROXYRESOLVER_H
#define DNSPROXYRESOLVER_H

#include <QHash>

#include <proxy/proxyserver.h>

#include "dnsproxyconn.h"
#include "dnsserversresolver.h"

// Sends the queries to the plain DNS servers by TCP through the proxy's tunnels (SOCKS5 or HTTP
// CONNECT): a connection per server, reused by the queries. The way through the proxy failed, the
// answer is REFUSED: the Dnscache doesn't cache it
class DnsProxyResolver : public DnsServersResolver
{
    Q_OBJECT

public:
    explicit DnsProxyResolver(QObject *parent = nullptr);

    const ProxyServer &proxy() const { return m_proxy; }

    // Another server's connections are closed, their queries resent by the new one
    void setProxy(const ProxyServer &proxy);

    // Of the parsed servers
    void setServers(const QList<ProxyTarget> &servers);

    // The servers' addresses with optional ports: the adapters' DNS servers aren't asked through
    // the proxy
    bool open(const QStringList &servers) override;

    bool isOwnQuery(const DnsQuery &query) const override;

    // Of "192.0.2.1", "192.0.2.1:53", "2001:db8::1", "[2001:db8::1]:53": empty with a wrong server
    static QList<ProxyTarget> parseServers(const QStringList &servers);

protected:
    QString serverName(int serverIndex) const override;

    void sendServerQuery(const DnsServersQueryPtr &query, int serverIndex) override;

    void serverTimedOut(const DnsServersQueryPtr &query, int serverIndex) override;

    quint8 failedRcode() const override;

private:
    // Null when the connection fails to open
    DnsProxyConn *openConn(int serverIndex, QString &errorMessage);

    void onConnClosed(DnsProxyConn *conn);

    void processConnQuery(const DnsServersQueryPtr &query, int serverIndex,
            DnsProxyConn::Failure failure, const QString &errorMessage);

    void setProxyFailed(const QString &errorMessage);

private:
    bool m_proxyFailed = false; // logged

    ProxyServer m_proxy;

    QList<ProxyTarget> m_servers;

    // By the server's index
    QHash<int, DnsProxyConn *> m_conns;
};

#endif // DNSPROXYRESOLVER_H
