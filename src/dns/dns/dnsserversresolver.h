#ifndef DNSSERVERSRESOLVER_H
#define DNSSERVERSRESOLVER_H

#include <QDeadlineTimer>

#include "dnsresolver.h"

struct DnsServersQuery
{
    int serverIndex = -1; // of the server asked now, -1 when resolved

    DnsRequest request;
    QByteArray data; // the query to send, without the id
    QList<int> serverIndexes; // of the servers to ask yet
    QString error; // of the last server asked
};

using DnsServersQueryPtr = std::shared_ptr<DnsServersQuery>;

// Sends the queries to the upstream servers in turn: to the first server, to the next ones when it
// fails or doesn't answer in time
class DnsServersResolver : public DnsResolver
{
    Q_OBJECT

public:
    static constexpr int requestTimeout = 4 * 1000; // msecs, of a server's answer

    explicit DnsServersResolver(QObject *parent = nullptr);

    void resolve(const DnsRequest &request) override;

protected:
    void setServersCount(int count);

    // Of the log
    virtual QString serverName(int serverIndex) const = 0;

    // Sends the query to the server: its response or error is processed then
    virtual void sendServerQuery(const DnsServersQueryPtr &query, int serverIndex) = 0;

    // The server didn't answer the query in time
    virtual void serverTimedOut(const DnsServersQueryPtr &query, int serverIndex);

    // Of the answer when no server answered
    virtual quint8 failedRcode() const;

    // The server's result after its timeout or the query's resolving
    static bool isLateResult(const DnsServersQueryPtr &query, int serverIndex)
    {
        return query->serverIndex != serverIndex;
    }

    void processResponse(
            const DnsServersQueryPtr &query, int serverIndex, const QByteArray &response);
    void processError(const DnsServersQueryPtr &query, int serverIndex, const QString &error);

    // The way to all servers failed: no other server is asked, the server isn't taken as failed
    void abortQuery(const DnsServersQueryPtr &query, int serverIndex, const QString &error);

private:
    // The servers to ask in turn: the failed ones are the last
    QList<int> serverIndexes() const;

    bool isServerFailed(int serverIndex) const;
    void setServerFailed(int serverIndex, bool failed);

    void sendQuery(const DnsServersQueryPtr &query);

    void finishQuery(const DnsServersQueryPtr &query, const DnsAnswer &answer);

private:
    // The servers' times to ask them after the other ones till
    QList<QDeadlineTimer> m_failedTimers;
};

#endif // DNSSERVERSRESOLVER_H
