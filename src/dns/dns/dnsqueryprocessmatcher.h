#ifndef DNSQUERYPROCESSMATCHER_H
#define DNSQUERYPROCESSMATCHER_H

#include <QHash>
#include <QList>
#include <QObject>

#include <functional>

#include "dnsqueryevent.h"

// Matches the DNS forwarder's queries from the DNS Client to the processes asked them, by the name
// and type of the DNS Client's events (DnsEtwListener's, flushed on request). A query's sent event
// (3010, one per packet: retries and TCP after TC too) gives its ClientPID; without it (Windows 10)
// the process is of an unused started event (3006) shortly before, the proxied one winning: the
// DNS Client merges the same queries of several processes, and the cached answers have 3006 too.
// The name's process is remembered for the retries and TCP, which have no 3006.
// A query without its sent event in time (not of the DNS Client, the events lost) gets process 0
class DnsQueryProcessMatcher : public QObject
{
    Q_OBJECT

public:
    // Whether the process's query of the name goes through its proxy
    using IsProxiedFunc = std::function<bool(quint32 pid, const QString &name)>;

    explicit DnsQueryProcessMatcher(QObject *parent = nullptr);

    void setIsProxied(const IsProxiedFunc &v) { m_isProxied = v; }

    bool hasPendingQueries() const { return !m_pendingQueries.isEmpty(); }

    // The process comes by queryMatched(), at once if the query's sent event is here
    void addQuery(quint64 queryId, const QString &name, quint16 type, qint64 nowUs);

    void addEvent(const DnsQueryEvent &event);

    // The flushes' round requested is done
    void onFlushed(qint64 nowUs);

signals:
    void flushRequested();

    // The process id is 0 when not matched
    void queryMatched(quint64 queryId, quint32 pid);

private:
    struct Key
    {
        quint16 type = 0;
        QString name; // normalized

        bool operator==(const Key &o) const { return type == o.type && name == o.name; }

        friend size_t qHash(const Key &key, size_t seed = 0)
        {
            return qHashMulti(seed, key.type, key.name);
        }
    };

    struct PendingQuery
    {
        quint32 flushRounds = 0; // when added
        quint64 id = 0;
        qint64 timeUs = 0; // when added
        Key key;
    };

    struct ProcessQuery
    {
        quint32 pid = 0;
        quint32 flushRounds = 0; // when added
        qint64 timeUs = 0;
        Key key;
    };

    struct KeyProcess
    {
        quint32 pid = 0;
        qint64 timeUs = 0;
    };

    struct Match
    {
        quint32 pid = 0;
        quint64 queryId = 0;
    };

    static Key makeKey(const QString &name, quint16 type);

    bool isProxied(const ProcessQuery &query) const
    {
        return m_isProxied && m_isProxied(query.pid, query.key.name);
    }

    void setNowUs(qint64 nowUs);
    void purge();
    void purgeKeyProcesses(qint64 minTimeUs);

    void matchPendingQueries();
    void expirePendingQueries();
    bool isPendingQueryExpired(const PendingQuery &query) const;
    void requestFlush();

    bool isSentQueryReady(const ProcessQuery &query) const;
    int readySentQueryIndex(const Key &key) const;

    quint32 takeSentQueryProcess(int index);

    static bool isStartedQueryOf(const ProcessQuery &query, const Key &key, qint64 sentTimeUs);
    int startedQueryIndex(const Key &key, qint64 sentTimeUs) const;
    static bool isStartedQueryBetter(
            const ProcessQuery &query, bool proxied, const ProcessQuery &other, bool otherProxied);

    quint32 takeStartedQueryProcess(const Key &key, qint64 sentTimeUs);

    void emitMatches(const QList<Match> &matches);

private:
    quint32 m_flushRounds = 0;

    qint64 m_nowUs = 0;

    QList<PendingQuery> m_pendingQueries;

    QList<ProcessQuery> m_sentQueries; // 3010
    QList<ProcessQuery> m_startedQueries; // 3006

    QHash<Key, KeyProcess> m_keyProcesses;

    IsProxiedFunc m_isProxied;
};

#endif // DNSQUERYPROCESSMATCHER_H
