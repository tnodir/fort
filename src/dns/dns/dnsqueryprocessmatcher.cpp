#include "dnsqueryprocessmatcher.h"

namespace {

// The process writes its started event 0.1-4 ms before the DNS Client's sent event
inline constexpr qint64 startedQueryWindowUs = 20 * 1000;

// The sent events of the queries not to the forwarder; the started events of the cached answers
inline constexpr qint64 eventLifetimeUs = 2 * 1000 * 1000;

// The DNS Client retries in 1 s
inline constexpr qint64 keyProcessLifetimeUs = 10 * 1000 * 1000;

// The rounds go on while the queries wait (~0.1 ms a round), the trace's thread may still process
// the events delivered by the last one: wait for a time. The first round done after a query may
// have started before it
inline constexpr qint64 queryTimeoutUs = 5 * 1000;
inline constexpr quint32 queryFlushRoundsMin = 1 + 1;

}

DnsQueryProcessMatcher::DnsQueryProcessMatcher(QObject *parent) : QObject(parent) { }

void DnsQueryProcessMatcher::addQuery(
        quint64 queryId, const QString &name, quint16 type, qint64 nowUs)
{
    setNowUs(nowUs);

    m_pendingQueries.append({ .flushRounds = m_flushRounds,
            .id = queryId,
            .timeUs = nowUs,
            .key = makeKey(name, type) });

    matchPendingQueries();

    requestFlush();
}

void DnsQueryProcessMatcher::addEvent(const DnsQueryEvent &event)
{
    setNowUs(event.timeUs);

    const ProcessQuery query = {
        .pid = event.pid,
        .flushRounds = m_flushRounds,
        .timeUs = event.timeUs,
        .key = makeKey(event.name, event.type),
    };

    if (!event.isSent) {
        m_startedQueries.append(query);
        return;
    }

    m_sentQueries.append(query);

    if (isSentQueryReady(query)) {
        matchPendingQueries();
    }
}

void DnsQueryProcessMatcher::onFlushed(qint64 nowUs)
{
    setNowUs(nowUs);

    ++m_flushRounds;

    matchPendingQueries();
    expirePendingQueries();

    requestFlush();
}

DnsQueryProcessMatcher::Key DnsQueryProcessMatcher::makeKey(const QString &name, quint16 type)
{
    QString s = name.toLower();
    if (s.endsWith('.')) {
        s.chop(1);
    }

    return { .type = type, .name = s };
}

void DnsQueryProcessMatcher::setNowUs(qint64 nowUs)
{
    if (nowUs <= m_nowUs)
        return;

    m_nowUs = nowUs;

    purge();
}

void DnsQueryProcessMatcher::purge()
{
    const qint64 eventMinTimeUs = m_nowUs - eventLifetimeUs;
    const auto isOld = [&](const ProcessQuery &query) { return query.timeUs < eventMinTimeUs; };

    m_sentQueries.removeIf(isOld);
    m_startedQueries.removeIf(isOld);

    purgeKeyProcesses(m_nowUs - keyProcessLifetimeUs);
}

void DnsQueryProcessMatcher::purgeKeyProcesses(qint64 minTimeUs)
{
    auto it = m_keyProcesses.begin();

    while (it != m_keyProcesses.end()) {
        it = (it->timeUs < minTimeUs) ? m_keyProcesses.erase(it) : std::next(it);
    }
}

void DnsQueryProcessMatcher::matchPendingQueries()
{
    QList<Match> matches;

    auto it = m_pendingQueries.begin();

    while (it != m_pendingQueries.end()) {
        const int index = readySentQueryIndex(it->key);
        if (index < 0) {
            ++it;
            continue;
        }

        matches.append({ .pid = takeSentQueryProcess(index), .queryId = it->id });

        it = m_pendingQueries.erase(it);
    }

    emitMatches(matches);
}

void DnsQueryProcessMatcher::expirePendingQueries()
{
    QList<Match> matches;

    m_pendingQueries.removeIf([&](const PendingQuery &query) {
        if (!isPendingQueryExpired(query))
            return false;

        matches.append({ .queryId = query.id });
        return true;
    });

    emitMatches(matches);
}

bool DnsQueryProcessMatcher::isPendingQueryExpired(const PendingQuery &query) const
{
    if (m_flushRounds - query.flushRounds < queryFlushRoundsMin)
        return false;

    return m_nowUs - query.timeUs >= queryTimeoutUs;
}

void DnsQueryProcessMatcher::requestFlush()
{
    if (hasPendingQueries()) {
        emit flushRequested();
    }
}

// Without the ClientPID the started events may come after the sent one: wait for the next round
bool DnsQueryProcessMatcher::isSentQueryReady(const ProcessQuery &query) const
{
    return query.pid != 0 || query.flushRounds != m_flushRounds;
}

int DnsQueryProcessMatcher::readySentQueryIndex(const Key &key) const
{
    int index = -1;

    for (int i = 0; i < m_sentQueries.size(); ++i) {
        const ProcessQuery &query = m_sentQueries[i];

        if (!(query.key == key && isSentQueryReady(query)))
            continue;

        if (index < 0 || query.timeUs < m_sentQueries[index].timeUs) {
            index = i;
        }
    }

    return index;
}

quint32 DnsQueryProcessMatcher::takeSentQueryProcess(int index)
{
    const ProcessQuery query = m_sentQueries.takeAt(index);

    quint32 pid = query.pid;

    if (pid == 0) {
        pid = takeStartedQueryProcess(query.key, query.timeUs);
    }

    if (pid == 0) {
        pid = m_keyProcesses.value(query.key).pid; // a retry or TCP
    }

    if (pid != 0) {
        m_keyProcesses.insert(query.key, { .pid = pid, .timeUs = query.timeUs });
    }

    return pid;
}

bool DnsQueryProcessMatcher::isStartedQueryOf(
        const ProcessQuery &query, const Key &key, qint64 sentTimeUs)
{
    const qint64 ageUs = sentTimeUs - query.timeUs;
    if (ageUs < 0 || ageUs > startedQueryWindowUs)
        return false;

    return query.key == key;
}

int DnsQueryProcessMatcher::startedQueryIndex(const Key &key, qint64 sentTimeUs) const
{
    int index = -1;
    bool indexProxied = false;

    for (int i = 0; i < m_startedQueries.size(); ++i) {
        const ProcessQuery &query = m_startedQueries[i];

        if (!isStartedQueryOf(query, key, sentTimeUs))
            continue;

        const bool proxied = isProxied(query);

        if (index < 0
                || isStartedQueryBetter(query, proxied, m_startedQueries[index], indexProxied)) {
            index = i;
            indexProxied = proxied;
        }
    }

    return index;
}

// The proxied process wins, then the earliest query
bool DnsQueryProcessMatcher::isStartedQueryBetter(
        const ProcessQuery &query, bool proxied, const ProcessQuery &other, bool otherProxied)
{
    if (proxied != otherProxied)
        return proxied;

    return query.timeUs < other.timeUs;
}

quint32 DnsQueryProcessMatcher::takeStartedQueryProcess(const Key &key, qint64 sentTimeUs)
{
    const int index = startedQueryIndex(key, sentTimeUs);
    if (index < 0)
        return 0;

    return m_startedQueries.takeAt(index).pid;
}

void DnsQueryProcessMatcher::emitMatches(const QList<Match> &matches)
{
    for (const Match &match : matches) {
        emit queryMatched(match.queryId, match.pid);
    }
}
