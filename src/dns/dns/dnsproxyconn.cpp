#include "dnsproxyconn.h"

#include <QtEndian>

#include <algorithm>

#include "dnsutil.h"

namespace {

inline constexpr int lengthFieldSize = 2; // of the TCP message's length

}

DnsProxyConn::DnsProxyConn(int serverIndex, QObject *parent) :
    QObject(parent), m_serverIndex(serverIndex)
{
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(idleTimeout);

    connect(&m_idleTimer, &QTimer::timeout, this, [&] { close(FailureNone); });

    connect(&m_tunnel, &ProxyTunnel::readyRead, this, &DnsProxyConn::readResponses);
    connect(&m_tunnel, &ProxyTunnel::failed, this, &DnsProxyConn::onTunnelFailed);
}

bool DnsProxyConn::hasQuery(const DnsServersQueryPtr &query) const
{
    return std::find(m_queries.cbegin(), m_queries.cend(), query) != m_queries.cend();
}

bool DnsProxyConn::isOwnQuery(const DnsQuery &query) const
{
    const DnsServersQueryPtr ownQuery = m_queries.value(query.id());

    return ownQuery && DnsUtil::isSameQuestion(ownQuery->request.query.record(), query.record());
}

bool DnsProxyConn::open(const ProxyServer &proxy, const ProxyTarget &server)
{
    // Unresolved: the relay doesn't connect by the host name either
    if (proxy.addresses.isEmpty()) {
        m_errorMessage = "No proxy addresses";
        return false;
    }

    if (!m_tunnel.start(proxy, ProxyHandshake::create(proxy, server))) {
        m_errorMessage = m_tunnel.errorMessage();
        return false;
    }

    return true;
}

void DnsProxyConn::sendQuery(const DnsServersQueryPtr &query)
{
    m_idleTimer.stop();

    const quint16 id = nextQueryId();
    m_queries.insert(id, query);

    QByteArray message(lengthFieldSize, Qt::Uninitialized);
    qToBigEndian(quint16(query->data.size()), message.data());

    message.append(query->data);
    qToBigEndian(id, message.data() + lengthFieldSize);

    m_tunnel.write(message);
}

void DnsProxyConn::timeout()
{
    if (m_tunnel.isOpen()) {
        close(FailureServer, "Timeout of the answer");
        return;
    }

    m_tunnel.timeout();
}

void DnsProxyConn::closeToResend()
{
    close(FailureResend);
}

QList<DnsServersQueryPtr> DnsProxyConn::takeQueries()
{
    return std::exchange(m_queries, {}).values();
}

void DnsProxyConn::onTunnelFailed()
{
    const QString &errorMessage = m_tunnel.errorMessage();

    if (!m_tunnel.isTargetError()) {
        close(FailureProxy, errorMessage);
        return;
    }

    // The server may close the idle connection while a query is sent
    close(m_answered ? FailureResend : FailureServer, errorMessage);
}

quint16 DnsProxyConn::nextQueryId()
{
    do {
        ++m_lastQueryId;
    } while (m_queries.contains(m_lastQueryId));

    return m_lastQueryId;
}

void DnsProxyConn::readResponses()
{
    m_input.append(m_tunnel.readAll());

    QByteArray response;
    while (takeResponse(response)) {
        processResponse(response);

        // By the handler
        if (m_closed)
            return;
    }

    if (m_queries.isEmpty()) {
        m_idleTimer.start();
    }
}

bool DnsProxyConn::takeResponse(QByteArray &response)
{
    if (m_input.size() < lengthFieldSize)
        return false;

    const int size = qFromBigEndian<quint16>(m_input.constData());
    const int messageSize = lengthFieldSize + size;

    if (m_input.size() < messageSize)
        return false;

    response = m_input.mid(lengthFieldSize, size);
    m_input.remove(0, messageSize);

    return true;
}

void DnsProxyConn::processResponse(const QByteArray &response)
{
    if (response.size() < int(sizeof(quint16)))
        return;

    const quint16 id = qFromBigEndian<quint16>(response.constData());

    const DnsServersQueryPtr query = m_queries.take(id);
    if (!query)
        return;

    m_answered = true;

    emit responseReceived(query, response);
}

void DnsProxyConn::close(Failure failure, const QString &errorMessage)
{
    if (m_closed)
        return;

    m_closed = true;
    m_failure = failure;
    m_errorMessage = errorMessage;

    m_idleTimer.stop();
    m_tunnel.stop();

    emit closed();
}
