#ifndef DNSHTTPSSERVER_H
#define DNSHTTPSSERVER_H

#include <QList>
#include <QUrl>

// A DNS over HTTPS server (RFC 8484) of the URL with the server's address: as its host, or as the
// host name's "ip" parameter, e.g. "https://dns.example/dns-query?ip=192.0.2.1"; by HTTP/3 only of
// the "h3" scheme, e.g. "h3://dns.example/dns-query?ip=192.0.2.1"
class DnsHttpsServer
{
public:
    enum Protocol : qint8 {
        ProtocolPlain = 0, // an address of a plain DNS server
        ProtocolHttps,
        ProtocolHttp3, // not in the Windows 7 build
    };

    DnsHttpsServer() = default;
    explicit DnsHttpsServer(const QUrl &url, const QString &verifyName = {});

    // The URL to request: by the server's address
    const QUrl &url() const { return m_url; }

    // The host name to verify the server's certificate by, empty to verify by the address
    const QString &verifyName() const { return m_verifyName; }

    bool parse(const QString &text);

    // The protocol of the server's text, valid or not
    static Protocol serverProtocol(const QString &text);

    // Whether the list has the servers of several protocols: a resolver is of one protocol
    static bool isMixedServers(const QStringList &servers);

    // Empty with a wrong server
    static QList<DnsHttpsServer> parseServers(const QStringList &servers);

    // The addresses of the valid HTTP/3 servers
    static QStringList http3Addresses(const QStringList &servers);

private:
    QUrl m_url;
    QString m_verifyName;
};

#endif // DNSHTTPSSERVER_H
