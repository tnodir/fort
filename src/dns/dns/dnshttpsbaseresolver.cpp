#include "dnshttpsbaseresolver.h"

#include <QLoggingCategory>

#include <algorithm>
#include <numeric>

namespace {

const QLoggingCategory LC("dns.httpsResolver");

inline constexpr int serverFailedTime = 5 * 60 * 1000; // msecs

}

DnsHttpsBaseResolver::DnsHttpsBaseResolver(QObject *parent) : DnsResolver(parent) { }

void DnsHttpsBaseResolver::setServers(const QList<DnsHttpsServer> &servers)
{
    m_servers = servers;
    m_failedTimers = QList<QDeadlineTimer>(servers.size());
}

bool DnsHttpsBaseResolver::open(const QStringList &servers)
{
    setServers(DnsHttpsServer::parseServers(servers));

    if (m_servers.isEmpty()) {
        qCWarning(LC) << "Servers error:" << servers;
        return false;
    }

    return true;
}

void DnsHttpsBaseResolver::resolve(const DnsRequest &request)
{
    // Without the id, for the HTTP caches
    const DnsHttpsQueryPtr query(
            new DnsHttpsQuery { request, request.query.write(/*id=*/0), serverIndexes() });

    sendQuery(query);
}

void DnsHttpsBaseResolver::processResponse(
        const DnsHttpsQueryPtr &query, int serverIndex, const QByteArray &response)
{
    const DnsRequest &request = query->request;

    DnsAnswer answer;
    if (!answer.setData(request.query, response, request.responseSizeMax())) {
        // The HTTP answer without the query's DNS response
        processError(query, serverIndex, QStringLiteral("Not a DNS response to the query"));
        return;
    }

    setServerFailed(serverIndex, false);

    emit resolved(request, answer);
}

void DnsHttpsBaseResolver::processError(
        const DnsHttpsQueryPtr &query, int serverIndex, const QString &error)
{
    query->error = error;

    if (!isServerFailed(serverIndex)) {
        qCWarning(LC) << "Server error:" << m_servers.at(serverIndex).url().host() << error;
    }

    setServerFailed(serverIndex, true);

    sendQuery(query);
}

QList<int> DnsHttpsBaseResolver::serverIndexes() const
{
    QList<int> indexes(m_servers.size());

    std::iota(indexes.begin(), indexes.end(), 0);

    std::stable_partition(indexes.begin(), indexes.end(),
            [&](int serverIndex) { return !isServerFailed(serverIndex); });

    return indexes;
}

bool DnsHttpsBaseResolver::isServerFailed(int serverIndex) const
{
    return !m_failedTimers.at(serverIndex).hasExpired();
}

void DnsHttpsBaseResolver::setServerFailed(int serverIndex, bool failed)
{
    m_failedTimers[serverIndex] = failed ? QDeadlineTimer(serverFailedTime) : QDeadlineTimer();
}

void DnsHttpsBaseResolver::sendQuery(const DnsHttpsQueryPtr &query)
{
    if (query->serverIndexes.isEmpty()) {
        DnsAnswer answer;
        answer.setError(query->request.query, query->error);

        emit resolved(query->request, answer);
        return;
    }

    const int serverIndex = query->serverIndexes.takeFirst();

    sendServerQuery(query, serverIndex);
}
