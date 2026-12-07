#include "dnshttpsbaseresolver.h"

#include <QLoggingCategory>
#include <QTimer>

#include <algorithm>
#include <numeric>

namespace {

const QLoggingCategory LC("dns.httpsResolver");

inline constexpr int serverFailedTime = 5 * 60 * 1000; // msecs

// The server's result after its timeout or the query's resolving
bool isLateResult(const DnsHttpsQueryPtr &query, int serverIndex)
{
    return query->serverIndex != serverIndex;
}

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
    const DnsHttpsQueryPtr query(new DnsHttpsQuery {
            .request = request,
            .data = request.query.write(/*id=*/0),
            .serverIndexes = serverIndexes(),
    });

    sendQuery(query);
}

void DnsHttpsBaseResolver::processResponse(
        const DnsHttpsQueryPtr &query, int serverIndex, const QByteArray &response)
{
    if (isLateResult(query, serverIndex))
        return;

    const DnsRequest &request = query->request;

    DnsAnswer answer;
    if (!answer.setData(request.query, response, request.responseSizeMax())) {
        // The HTTP answer without the query's DNS response
        processError(query, serverIndex, QStringLiteral("Not a DNS response to the query"));
        return;
    }

    setServerFailed(serverIndex, false);

    finishQuery(query, answer);
}

void DnsHttpsBaseResolver::processError(
        const DnsHttpsQueryPtr &query, int serverIndex, const QString &error)
{
    if (isLateResult(query, serverIndex))
        return;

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

        finishQuery(query, answer);
        return;
    }

    const int serverIndex = query->serverIndexes.takeFirst();
    query->serverIndex = serverIndex;

    // The server's transport may extend its own timeouts while some data comes
    QTimer::singleShot(requestTimeout, this, [=, this] {
        processError(query, serverIndex, QStringLiteral("Timeout of the answer"));
    });

    sendServerQuery(query, serverIndex);
}

void DnsHttpsBaseResolver::finishQuery(const DnsHttpsQueryPtr &query, const DnsAnswer &answer)
{
    query->serverIndex = -1;

    emit resolved(query->request, answer);
}
