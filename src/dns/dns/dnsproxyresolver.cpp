#include "dnsproxyresolver.h"

#include <QLoggingCategory>

#include <ares.h>

#include <algorithm>

namespace {

const QLoggingCategory LC("dns.proxyResolver");

inline constexpr quint16 dnsPort = 53;

bool parseServerAddress(QStringView text, ProxyTarget &server)
{
    if (text.startsWith('[') && text.endsWith(']')) {
        text = text.mid(1, text.size() - 2);
    }

    return server.address.setAddress(text.toString());
}

bool parseServer(const QString &text, ProxyTarget &server)
{
    if (server.address.setAddress(text)) {
        server.port = dnsPort;
        return true;
    }

    const qsizetype portPos = text.lastIndexOf(':');
    if (portPos < 0)
        return false;

    bool ok;
    server.port = QStringView(text).mid(portPos + 1).toUShort(&ok);

    if (!ok || server.port == 0)
        return false;

    return parseServerAddress(QStringView(text).left(portPos), server);
}

}

DnsProxyResolver::DnsProxyResolver(QObject *parent) : DnsServersResolver(parent) { }

void DnsProxyResolver::setProxy(const ProxyServer &proxy)
{
    const bool isSameServer = proxy.isSameServer(m_proxy);

    // The refreshed addresses are of the next connections
    m_proxy = proxy;

    if (isSameServer)
        return;

    m_proxyFailed = false;

    const QList<DnsProxyConn *> conns = m_conns.values();
    for (DnsProxyConn *conn : conns) {
        conn->closeToResend();
    }
}

void DnsProxyResolver::setServers(const QList<ProxyTarget> &servers)
{
    m_servers = servers;

    setServersCount(int(m_servers.size()));
}

bool DnsProxyResolver::open(const QStringList &servers)
{
    setServers(parseServers(servers));

    if (m_servers.isEmpty()) {
        qCWarning(LC) << "Servers error:" << servers;
        return false;
    }

    return true;
}

bool DnsProxyResolver::isOwnQuery(const DnsQuery &query) const
{
    return std::any_of(m_conns.cbegin(), m_conns.cend(),
            [&](const DnsProxyConn *conn) { return conn->isOwnQuery(query); });
}

QList<ProxyTarget> DnsProxyResolver::parseServers(const QStringList &servers)
{
    QList<ProxyTarget> list;

    for (const QString &text : servers) {
        ProxyTarget server;
        if (!parseServer(text, server))
            return {};

        list.append(server);
    }

    return list;
}

QString DnsProxyResolver::serverName(int serverIndex) const
{
    return m_servers.at(serverIndex).address.toString();
}

void DnsProxyResolver::sendServerQuery(const DnsServersQueryPtr &query, int serverIndex)
{
    QString errorMessage;

    DnsProxyConn *conn = m_conns.value(serverIndex);
    if (!conn) {
        conn = openConn(serverIndex, errorMessage);
    }

    if (!conn) {
        setProxyFailed(errorMessage);
        abortQuery(query, serverIndex, errorMessage);
        return;
    }

    // The own queue isn't the server's failure
    if (conn->isFull()) {
        abortQuery(query, serverIndex, QStringLiteral("Too many queries"));
        return;
    }

    conn->sendQuery(query);
}

void DnsProxyResolver::serverTimedOut(const DnsServersQueryPtr &query, int serverIndex)
{
    DnsProxyConn *conn = m_conns.value(serverIndex);

    // Its other queries are of a stalled connection too
    if (conn && conn->hasQuery(query)) {
        conn->timeout();
        return;
    }

    DnsServersResolver::serverTimedOut(query, serverIndex);
}

quint8 DnsProxyResolver::failedRcode() const
{
    return ARES_RCODE_REFUSED;
}

DnsProxyConn *DnsProxyResolver::openConn(int serverIndex, QString &errorMessage)
{
    auto conn = new DnsProxyConn(serverIndex, this);

    if (!conn->open(m_proxy, m_servers.at(serverIndex))) {
        errorMessage = conn->errorMessage();
        delete conn;
        return nullptr;
    }

    connect(conn, &DnsProxyConn::responseReceived, this,
            [=, this](const DnsServersQueryPtr &query, const QByteArray &response) {
                m_proxyFailed = false;

                processResponse(query, serverIndex, response);
            });

    connect(conn, &DnsProxyConn::closed, this, [=, this] { onConnClosed(conn); });

    m_conns.insert(serverIndex, conn);

    return conn;
}

void DnsProxyResolver::onConnClosed(DnsProxyConn *conn)
{
    const int serverIndex = conn->serverIndex();

    m_conns.remove(serverIndex);
    conn->deleteLater();

    const DnsProxyConn::Failure failure = conn->failure();
    const QString errorMessage = conn->errorMessage();

    if (failure == DnsProxyConn::FailureProxy) {
        setProxyFailed(errorMessage);
    }

    const QList<DnsServersQueryPtr> queries = conn->takeQueries();
    for (const DnsServersQueryPtr &query : queries) {
        processConnQuery(query, serverIndex, failure, errorMessage);
    }
}

void DnsProxyResolver::processConnQuery(const DnsServersQueryPtr &query, int serverIndex,
        DnsProxyConn::Failure failure, const QString &errorMessage)
{
    switch (failure) {
    case DnsProxyConn::FailureProxy:
        abortQuery(query, serverIndex, errorMessage);
        break;
    case DnsProxyConn::FailureServer:
        processError(query, serverIndex, errorMessage);
        break;
    case DnsProxyConn::FailureResend:
        if (!isLateResult(query, serverIndex)) {
            sendServerQuery(query, serverIndex);
        }
        break;
    default:
        break;
    }
}

void DnsProxyResolver::setProxyFailed(const QString &errorMessage)
{
    if (!m_proxyFailed) {
        qCWarning(LC) << "Proxy error:" << m_proxy.host << errorMessage;
    }

    m_proxyFailed = true;
}
