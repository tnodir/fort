#include "dnsserversresolver.h"

#include <QLoggingCategory>
#include <QTimer>

#include <ares.h>

#include <algorithm>
#include <numeric>

namespace {

const QLoggingCategory LC("dns.serversResolver");

inline constexpr int serverFailedTime = 5 * 60 * 1000; // msecs

}

DnsServersResolver::DnsServersResolver(QObject *parent) : DnsResolver(parent) { }

void DnsServersResolver::resolve(const DnsRequest &request)
{
    // Without the id, for the HTTP caches
    const DnsServersQueryPtr query(new DnsServersQuery {
            .request = request,
            .data = request.query.write(/*id=*/0),
            .serverIndexes = serverIndexes(),
    });

    sendQuery(query);
}

void DnsServersResolver::setServersCount(int count)
{
    m_failedTimers = QList<QDeadlineTimer>(count);
}

void DnsServersResolver::serverTimedOut(const DnsServersQueryPtr &query, int serverIndex)
{
    processError(query, serverIndex, QStringLiteral("Timeout of the answer"));
}

quint8 DnsServersResolver::failedRcode() const
{
    return ARES_RCODE_SERVFAIL;
}

void DnsServersResolver::processResponse(
        const DnsServersQueryPtr &query, int serverIndex, const QByteArray &response)
{
    if (isLateResult(query, serverIndex))
        return;

    const DnsRequest &request = query->request;

    DnsAnswer answer;
    if (!answer.setData(request.query, response, request.responseSizeMax())) {
        // The server's answer without the query's DNS response
        processError(query, serverIndex, QStringLiteral("Not a DNS response to the query"));
        return;
    }

    setServerFailed(serverIndex, false);

    finishQuery(query, answer);
}

void DnsServersResolver::processError(
        const DnsServersQueryPtr &query, int serverIndex, const QString &error)
{
    if (isLateResult(query, serverIndex))
        return;

    query->error = error;

    if (!isServerFailed(serverIndex)) {
        qCWarning(LC) << "Server error:" << serverName(serverIndex) << error;
    }

    setServerFailed(serverIndex, true);

    sendQuery(query);
}

void DnsServersResolver::abortQuery(
        const DnsServersQueryPtr &query, int serverIndex, const QString &error)
{
    if (isLateResult(query, serverIndex))
        return;

    query->error = error;
    query->serverIndexes.clear();

    sendQuery(query);
}

QList<int> DnsServersResolver::serverIndexes() const
{
    QList<int> indexes(m_failedTimers.size());

    std::iota(indexes.begin(), indexes.end(), 0);

    std::stable_partition(indexes.begin(), indexes.end(),
            [&](int serverIndex) { return !isServerFailed(serverIndex); });

    return indexes;
}

bool DnsServersResolver::isServerFailed(int serverIndex) const
{
    return !m_failedTimers.at(serverIndex).hasExpired();
}

void DnsServersResolver::setServerFailed(int serverIndex, bool failed)
{
    m_failedTimers[serverIndex] = failed ? QDeadlineTimer(serverFailedTime) : QDeadlineTimer();
}

void DnsServersResolver::sendQuery(const DnsServersQueryPtr &query)
{
    if (query->serverIndexes.isEmpty()) {
        DnsAnswer answer;
        answer.setError(query->request.query, query->error, failedRcode());

        finishQuery(query, answer);
        return;
    }

    const int serverIndex = query->serverIndexes.takeFirst();
    query->serverIndex = serverIndex;

    // The server's transport may extend its own timeouts while some data comes
    QTimer::singleShot(requestTimeout, this, [=, this] {
        if (isLateResult(query, serverIndex))
            return;

        serverTimedOut(query, serverIndex);
    });

    sendServerQuery(query, serverIndex);
}

void DnsServersResolver::finishQuery(const DnsServersQueryPtr &query, const DnsAnswer &answer)
{
    query->serverIndex = -1;

    emit resolved(query->request, answer);
}
