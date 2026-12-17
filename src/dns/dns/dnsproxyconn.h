#ifndef DNSPROXYCONN_H
#define DNSPROXYCONN_H

#include <QHash>
#include <QObject>
#include <QTimer>

#include <proxy/proxytunnel.h>

#include "dnsserversresolver.h"

// A TCP connection to the DNS server through the proxy: its queries are pipelined by their own ids,
// the responses come in any order (RFC 7766)
class DnsProxyConn : public QObject
{
    Q_OBJECT

public:
    enum Failure : qint8 {
        FailureNone = 0, // closed idle
        FailureProxy, // the proxy failed: it reaches no server
        FailureServer, // the server failed or isn't reachable by the proxy
        FailureResend, // the reused connection was closed: the queries are to resend by a new one
    };

    static constexpr int idleTimeout = 10 * 1000; // msecs
    static constexpr int queriesMax = 4096;

    explicit DnsProxyConn(int serverIndex, QObject *parent = nullptr);

    int serverIndex() const { return m_serverIndex; }

    // Of the closed connection
    Failure failure() const { return m_failure; }
    const QString &errorMessage() const { return m_errorMessage; }

    bool isFull() const { return m_queries.size() >= queriesMax; }

    bool hasQuery(const DnsServersQueryPtr &query) const;

    // Whether the query, received by the forwarder, is the connection's own one: a loop
    bool isOwnQuery(const DnsQuery &query) const;

    // Returns false when the handshake fails by the fields
    bool open(const ProxyServer &proxy, const ProxyTarget &server);

    void sendQuery(const DnsServersQueryPtr &query);

    // The query wasn't answered in time
    void timeout();

    // Closes the connection with its queries to resend by a new one
    void closeToResend();

    // Of the closed connection
    QList<DnsServersQueryPtr> takeQueries();

signals:
    void responseReceived(const DnsServersQueryPtr &query, const QByteArray &response);
    void closed();

private:
    void onTunnelFailed();

    quint16 nextQueryId();

    void readResponses();
    bool takeResponse(QByteArray &response);
    void processResponse(const QByteArray &response);

    void close(Failure failure, const QString &errorMessage = {});

private:
    bool m_closed = false;
    bool m_answered = false; // reused after an answer

    Failure m_failure = FailureNone;

    quint16 m_lastQueryId = 0;

    int m_serverIndex = -1;

    QString m_errorMessage;

    QByteArray m_input;

    // The sent queries by their ids
    QHash<quint16, DnsServersQueryPtr> m_queries;

    ProxyTunnel m_tunnel;
    QTimer m_idleTimer;
};

#endif // DNSPROXYCONN_H
