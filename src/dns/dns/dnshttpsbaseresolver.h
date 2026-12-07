#ifndef DNSHTTPSBASERESOLVER_H
#define DNSHTTPSBASERESOLVER_H

#include <QDeadlineTimer>

#include "dnshttpsserver.h"
#include "dnsresolver.h"

struct DnsHttpsQuery
{
    int serverIndex = -1; // of the server asked now, -1 when resolved

    DnsRequest request;
    QByteArray data; // the query to send
    QList<int> serverIndexes; // of the servers to ask yet
    QString error; // of the last server asked
};

using DnsHttpsQueryPtr = std::shared_ptr<DnsHttpsQuery>;

// Sends the queries to the upstream servers by DNS over HTTPS (RFC 8484): to the first server,
// to the next ones when it fails or doesn't answer in time
class DnsHttpsBaseResolver : public DnsResolver
{
    Q_OBJECT

public:
    static constexpr int requestTimeout = 4 * 1000; // msecs, of a server's answer

    explicit DnsHttpsBaseResolver(QObject *parent = nullptr);

    const QList<DnsHttpsServer> &servers() const { return m_servers; }
    void setServers(const QList<DnsHttpsServer> &servers);

    // The comma-separated URLs
    bool open(const QStringList &servers) override;

    void resolve(const DnsRequest &request) override;

protected:
    // Sends the query to the server: its response or error is processed then
    virtual void sendServerQuery(const DnsHttpsQueryPtr &query, int serverIndex) = 0;

    void processResponse(
            const DnsHttpsQueryPtr &query, int serverIndex, const QByteArray &response);
    void processError(const DnsHttpsQueryPtr &query, int serverIndex, const QString &error);

private:
    // The servers to ask in turn: the failed ones are the last
    QList<int> serverIndexes() const;

    bool isServerFailed(int serverIndex) const;
    void setServerFailed(int serverIndex, bool failed);

    void sendQuery(const DnsHttpsQueryPtr &query);

    void finishQuery(const DnsHttpsQueryPtr &query, const DnsAnswer &answer);

private:
    QList<DnsHttpsServer> m_servers;

    // The servers' times to ask them after the other ones till
    QList<QDeadlineTimer> m_failedTimers;
};

#endif // DNSHTTPSBASERESOLVER_H
