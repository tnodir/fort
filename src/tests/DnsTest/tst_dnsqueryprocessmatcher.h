#pragma once

#include <QEventLoop>
#include <QHostInfo>
#include <QSemaphore>
#include <QThread>

#include <atomic>
#include <mutex>
#include <thread>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <googletest.h>

#include <dns/dnsetwlistener.h>
#include <dns/dnsqueryprocessmatcher.h>

class DnsQueryProcessMatcherTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void addQuery(quint64 queryId, const QString &name, qint64 nowUs);
    void addStarted(quint32 pid, const QString &name, qint64 timeUs);
    void addSent(quint32 clientPid, const QString &name, qint64 timeUs);
    void flushRound(qint64 nowUs);

    quint32 matchedPid(quint64 queryId) const { return m_matches.value(queryId, quint32(-1)); }

protected:
    int m_flushRequests = 0;

    QHash<quint64, quint32> m_matches;

    DnsQueryProcessMatcher m_matcher;
};

namespace {

inline constexpr quint16 typeA = 1;

inline constexpr qint64 baseUs = 1000 * 1000 * 1000;
inline constexpr qint64 msUs = 1000;

}

void DnsQueryProcessMatcherTest::SetUp()
{
    QObject::connect(
            &m_matcher, &DnsQueryProcessMatcher::flushRequested, [&] { ++m_flushRequests; });
    QObject::connect(&m_matcher, &DnsQueryProcessMatcher::queryMatched,
            [&](quint64 queryId, quint32 pid) { m_matches.insert(queryId, pid); });
}

void DnsQueryProcessMatcherTest::TearDown() { }

void DnsQueryProcessMatcherTest::addQuery(quint64 queryId, const QString &name, qint64 nowUs)
{
    m_matcher.addQuery(queryId, name, typeA, nowUs);
}

void DnsQueryProcessMatcherTest::addStarted(quint32 pid, const QString &name, qint64 timeUs)
{
    m_matcher.addEvent({ .type = typeA, .pid = pid, .timeUs = timeUs, .name = name });
}

void DnsQueryProcessMatcherTest::addSent(quint32 clientPid, const QString &name, qint64 timeUs)
{
    m_matcher.addEvent(
            { .isSent = true, .type = typeA, .pid = clientPid, .timeUs = timeUs, .name = name });
}

void DnsQueryProcessMatcherTest::flushRound(qint64 nowUs)
{
    m_matcher.onFlushed(nowUs);
}

TEST_F(DnsQueryProcessMatcherTest, clientPid)
{
    addQuery(1, "example.com", baseUs + 1 * msUs);

    ASSERT_EQ(m_flushRequests, 1);
    ASSERT_TRUE(m_matcher.hasPendingQueries());

    addStarted(100, "example.com", baseUs - 1 * msUs);
    addSent(200, "example.com", baseUs);

    ASSERT_EQ(matchedPid(1), 200);
    ASSERT_FALSE(m_matcher.hasPendingQueries());

    flushRound(baseUs + 2 * msUs);
    ASSERT_EQ(m_flushRequests, 1);
}

TEST_F(DnsQueryProcessMatcherTest, sentEventBeforeQuery)
{
    addSent(200, "Example.COM.", baseUs);

    addQuery(1, "example.com", baseUs + 1 * msUs);

    ASSERT_EQ(matchedPid(1), 200);
    ASSERT_EQ(m_flushRequests, 0);
}

TEST_F(DnsQueryProcessMatcherTest, otherNameOrType)
{
    addQuery(1, "example.com", baseUs + 1 * msUs);

    addSent(200, "example.org", baseUs);
    m_matcher.addEvent(
            { .isSent = true, .type = 28, .pid = 300, .timeUs = baseUs, .name = "example.com" });

    ASSERT_TRUE(m_matcher.hasPendingQueries());
}

TEST_F(DnsQueryProcessMatcherTest, sentEventsInOrder)
{
    addQuery(1, "example.com", baseUs + 2 * msUs);
    addQuery(2, "example.com", baseUs + 2 * msUs);

    addSent(300, "example.com", baseUs + 1 * msUs);
    ASSERT_EQ(matchedPid(1), 300);

    addSent(200, "example.com", baseUs);
    ASSERT_EQ(matchedPid(2), 200);
}

TEST_F(DnsQueryProcessMatcherTest, oldSentEventPurged)
{
    addSent(200, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 3000 * msUs);

    ASSERT_TRUE(m_matcher.hasPendingQueries());
}

TEST_F(DnsQueryProcessMatcherTest, startedEventAfterRound)
{
    addQuery(1, "example.com", baseUs + 1 * msUs);

    addSent(0, "example.com", baseUs);
    ASSERT_TRUE(m_matcher.hasPendingQueries());

    addStarted(100, "example.com", baseUs - 1 * msUs);
    ASSERT_TRUE(m_matcher.hasPendingQueries());

    flushRound(baseUs + 2 * msUs);
    ASSERT_EQ(matchedPid(1), 100);
}

TEST_F(DnsQueryProcessMatcherTest, startedEventWindow)
{
    addStarted(100, "example.com", baseUs - 30 * msUs);
    addStarted(200, "example.com", baseUs + 1 * msUs);
    addSent(0, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 2 * msUs);
    flushRound(baseUs + 3 * msUs);

    ASSERT_EQ(matchedPid(1), 0);
}

TEST_F(DnsQueryProcessMatcherTest, earliestStartedEvent)
{
    addStarted(100, "example.com", baseUs - 2 * msUs);
    addStarted(200, "example.com", baseUs - 3 * msUs);
    addStarted(300, "example.com", baseUs - 1 * msUs);
    addSent(0, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 1 * msUs);
    flushRound(baseUs + 2 * msUs);

    ASSERT_EQ(matchedPid(1), 200);
}

TEST_F(DnsQueryProcessMatcherTest, proxiedStartedEventWins)
{
    m_matcher.setIsProxied([](quint32 pid, const QString &name) {
        return (pid == 300 || pid == 400) && name == "example.com";
    });

    addStarted(100, "example.com", baseUs - 3 * msUs);
    addStarted(400, "example.com", baseUs - 1 * msUs);
    addStarted(300, "example.com", baseUs - 2 * msUs);
    addSent(0, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 1 * msUs);
    flushRound(baseUs + 2 * msUs);

    ASSERT_EQ(matchedPid(1), 300);

    // The unused started events stay for the next query
    addSent(0, "example.com", baseUs + 1 * msUs);

    addQuery(2, "example.com", baseUs + 2 * msUs);
    flushRound(baseUs + 3 * msUs);

    ASSERT_EQ(matchedPid(2), 400);
}

TEST_F(DnsQueryProcessMatcherTest, retriesByName)
{
    addStarted(100, "example.com", baseUs - 1 * msUs);
    addSent(0, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 1 * msUs);
    flushRound(baseUs + 2 * msUs);
    ASSERT_EQ(matchedPid(1), 100);

    // UDP retry
    addSent(0, "example.com", baseUs + 1000 * msUs);
    addQuery(2, "example.com", baseUs + 1001 * msUs);
    flushRound(baseUs + 1002 * msUs);
    ASSERT_EQ(matchedPid(2), 100);

    // TCP after TC
    addSent(0, "example.com", baseUs + 1002 * msUs);
    addQuery(3, "example.com", baseUs + 1003 * msUs);
    flushRound(baseUs + 1004 * msUs);
    ASSERT_EQ(matchedPid(3), 100);

    // Forgotten
    addSent(0, "example.com", baseUs + 12000 * msUs);
    addQuery(4, "example.com", baseUs + 12001 * msUs);
    flushRound(baseUs + 12002 * msUs);
    ASSERT_EQ(matchedPid(4), 0);
}

TEST_F(DnsQueryProcessMatcherTest, startedEventOverRetry)
{
    addStarted(100, "example.com", baseUs - 1 * msUs);
    addSent(0, "example.com", baseUs);

    addQuery(1, "example.com", baseUs + 1 * msUs);
    flushRound(baseUs + 2 * msUs);
    ASSERT_EQ(matchedPid(1), 100);

    // Another process's query after the answer
    addStarted(200, "example.com", baseUs + 500 * msUs);
    addSent(0, "example.com", baseUs + 501 * msUs);

    addQuery(2, "example.com", baseUs + 502 * msUs);
    flushRound(baseUs + 503 * msUs);
    ASSERT_EQ(matchedPid(2), 200);
}

TEST_F(DnsQueryProcessMatcherTest, timeout)
{
    addQuery(1, "example.com", baseUs);

    flushRound(baseUs + 1 * msUs);
    flushRound(baseUs + 4 * msUs);
    ASSERT_TRUE(m_matcher.hasPendingQueries());

    flushRound(baseUs + 5 * msUs);
    ASSERT_EQ(matchedPid(1), 0);
    ASSERT_EQ(m_flushRequests, 1 + 2);
}

TEST_F(DnsQueryProcessMatcherTest, timeoutAfterRounds)
{
    addQuery(1, "example.com", baseUs);

    flushRound(baseUs + 10 * msUs);
    ASSERT_TRUE(m_matcher.hasPendingQueries());

    flushRound(baseUs + 11 * msUs);
    ASSERT_EQ(matchedPid(1), 0);
}

namespace {

struct EtwEvents
{
    std::atomic<qint64> flushedUs = 0;
    std::atomic<qint64> probeSentUs = 0; // the probe's sent event received

    std::mutex mutex;
    QString probeName;
    QList<DnsQueryEvent> events;
};

void addQueryEvent(EtwEvents &etw, const DnsQueryEvent &event)
{
    const std::lock_guard lock(etw.mutex);

    etw.events.append(event);

    if (event.isSent && event.name.compare(etw.probeName, Qt::CaseInsensitive) == 0) {
        etw.probeSentUs = DnsEtwListener::currentTimeUs();
    }
}

bool hasQueryEvent(EtwEvents &etw, const QString &name, bool isSent)
{
    const std::lock_guard lock(etw.mutex);

    return std::any_of(etw.events.begin(), etw.events.end(), [&](const DnsQueryEvent &event) {
        return event.isSent == isSent && event.name.compare(name, Qt::CaseInsensitive) == 0;
    });
}

void printQueryEvents(EtwEvents &etw, const QString &name)
{
    const std::lock_guard lock(etw.mutex);

    for (const DnsQueryEvent &event : std::as_const(etw.events)) {
        if (event.name.compare(name, Qt::CaseInsensitive) != 0)
            continue;

        qDebug().noquote() << QString("event %1: type %2, pid %3 (own %4), time %5 us")
                                      .arg(event.isSent ? 3010 : 3006)
                                      .arg(event.type)
                                      .arg(event.pid)
                                      .arg(GetCurrentProcessId())
                                      .arg(event.timeUs);
    }
}

int waitQueryEvents(
        DnsEtwListener &listener, QSemaphore &flushed, EtwEvents &etw, const QString &name)
{
    for (int round = 1; round <= 10; ++round) {
        listener.requestFlush();
        flushed.acquire();

        if (hasQueryEvent(etw, name, /*isSent=*/false) && hasQueryEvent(etw, name, /*isSent=*/true))
            return round;

        QThread::msleep(10);
    }

    return 0;
}

struct UsageTimes
{
    qint64 timeUs = 0;
    qint64 processUs = 0;
    qint64 systemBusyUs = 0;
};

qint64 fileTimeUs(const FILETIME &ft)
{
    return qint64((quint64(ft.dwHighDateTime) << 32) | ft.dwLowDateTime) / 10;
}

UsageTimes usageTimes()
{
    FILETIME creation, exit, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);

    FILETIME idle, sysKernel, sysUser;
    GetSystemTimes(&idle, &sysKernel, &sysUser);

    return {
        .timeUs = DnsEtwListener::currentTimeUs(),
        .processUs = fileTimeUs(kernel) + fileTimeUs(user),
        .systemBusyUs = fileTimeUs(sysKernel) + fileTimeUs(sysUser) - fileTimeUs(idle),
    };
}

UsageTimes usageTimesSince(const UsageTimes &start)
{
    const UsageTimes end = usageTimes();

    return {
        .timeUs = end.timeUs - start.timeUs,
        .processUs = end.processUs - start.processUs,
        .systemBusyUs = end.systemBusyUs - start.systemBusyUs,
    };
}

// The sent event's delivery after the end of the round flushed it
void measureEventLags(DnsEtwListener &listener, QSemaphore &flushed, EtwEvents &etw, int count)
{
    QList<qint64> lags;

    for (int i = 0; i < count; ++i) {
        {
            const std::lock_guard lock(etw.mutex);
            etw.probeName = QString("fort-lag-%1.invalid").arg(DnsEtwListener::currentTimeUs());
        }
        etw.probeSentUs = 0;

        std::thread resolver([name = etw.probeName] { QHostInfo::fromName(name); });
        QThread::msleep(20);

        listener.requestFlush();
        flushed.acquire();

        const qint64 flushedUs = etw.flushedUs;
        while (etw.probeSentUs == 0 && DnsEtwListener::currentTimeUs() - flushedUs < 100000) {
            std::this_thread::yield();
        }

        lags.append(etw.probeSentUs == 0 ? -1 : etw.probeSentUs - flushedUs);

        resolver.join();
    }

    QStringList texts;
    for (const qint64 lag : lags) {
        texts.append(QString::number(lag));
    }

    qDebug().noquote() << "Sent events after the rounds' end, us (-1: none in 100 ms):"
                       << texts.join(' ');
}

// Per round, less the usage without the rounds for the same time
void measureFlushRounds(DnsEtwListener &listener, QSemaphore &flushed, int count)
{
    const UsageTimes baseStart = usageTimes();
    QThread::msleep(1000);
    const UsageTimes base = usageTimesSince(baseStart);

    const UsageTimes roundsStart = usageTimes();
    for (int i = 0; i < count; ++i) {
        listener.requestFlush();
        flushed.acquire();
    }
    const UsageTimes rounds = usageTimesSince(roundsStart);

    const double baseRatio = double(rounds.timeUs) / base.timeUs;
    const double processUs = rounds.processUs - base.processUs * baseRatio;
    const double systemBusyUs = rounds.systemBusyUs - base.systemBusyUs * baseRatio;

    qDebug().noquote() << QString("%1 rounds: %2 us per round; CPU per round: process %3 us, "
                                  "system %4 us")
                                  .arg(count)
                                  .arg(double(rounds.timeUs) / count, 0, 'f', 1)
                                  .arg(processUs / count, 0, 'f', 1)
                                  .arg(systemBusyUs / count, 0, 'f', 1);
}

}

// Needs the administrator's rights
TEST(DnsEtwListenerTest, DISABLED_queryEvents)
{
    EtwEvents etw;
    QSemaphore flushed;

    DnsEtwListener listener("FortFirewallDnsTest");

    QObject::connect(
            &listener, &DnsEtwListener::queryEventReceived, &listener,
            [&](const DnsQueryEvent &event) { addQueryEvent(etw, event); }, Qt::DirectConnection);
    QObject::connect(
            &listener, &DnsEtwListener::flushed, &listener,
            [&] {
                etw.flushedUs = DnsEtwListener::currentTimeUs();
                flushed.release();
            },
            Qt::DirectConnection);

    listener.setQueryEventsEnabled(true);
    listener.setStartedEventsKept(true);
    ASSERT_TRUE(listener.open());

    const QString name = QString("fort-etw-%1.invalid").arg(DnsEtwListener::currentTimeUs());
    QHostInfo::fromName(name);

    const int waitRounds = waitQueryEvents(listener, flushed, etw, name);
    printQueryEvents(etw, name);
    ASSERT_NE(waitRounds, 0);

    qDebug() << "Rounds to deliver the query's events:" << waitRounds;

    measureEventLags(listener, flushed, etw, 20);

    measureFlushRounds(listener, flushed, 1000);

    // While the DNS Client writes the events
    std::atomic<bool> resolving = true;
    std::thread resolver([&] {
        while (resolving) {
            QHostInfo::fromName(
                    QString("fort-etw-%1.invalid").arg(DnsEtwListener::currentTimeUs()));
        }
    });

    measureFlushRounds(listener, flushed, 1000);

    resolving = false;
    resolver.join();

    listener.close();
}

namespace {

// Without the sent events' ClientPID (as on Windows 10) the started events give the process
int matchProbeQueries(bool withClientPid)
{
    DnsEtwListener listener("FortFirewallDnsTest");
    DnsQueryProcessMatcher matcher;

    int rounds = 0;

    QObject::connect(
            &listener, &DnsEtwListener::queryEventReceived, &matcher,
            [&](DnsQueryEvent event) {
                if (!withClientPid && event.isSent) {
                    event.pid = 0;
                }
                matcher.addEvent(event);
            },
            Qt::QueuedConnection);
    QObject::connect(
            &listener, &DnsEtwListener::flushed, &matcher,
            [&] {
                ++rounds;
                matcher.onFlushed(DnsEtwListener::currentTimeUs());
            },
            Qt::QueuedConnection);
    QObject::connect(&matcher, &DnsQueryProcessMatcher::flushRequested, &listener,
            &DnsEtwListener::requestFlush);

    listener.setQueryEventsEnabled(true);
    listener.setStartedEventsKept(!withClientPid);
    if (!listener.open())
        return -1;

    QEventLoop loop;
    quint32 matchedPid = 0;

    QObject::connect(&matcher, &DnsQueryProcessMatcher::queryMatched, &loop,
            [&](quint64 /*queryId*/, quint32 pid) {
                matchedPid = pid;
                loop.quit();
            });

    int matchedCount = 0;

    for (int i = 0; i < 20; ++i) {
        const QString name = QString("fort-match-%1.invalid").arg(DnsEtwListener::currentTimeUs());

        std::thread resolver([name] { QHostInfo::fromName(name); });
        QThread::msleep(20);

        rounds = 0;
        const qint64 startUs = DnsEtwListener::currentTimeUs();

        matcher.addQuery(i, name, /*type=*/1, startUs);
        if (matcher.hasPendingQueries()) {
            loop.exec();
        }

        const qint64 timeUs = DnsEtwListener::currentTimeUs() - startUs;

        qDebug().noquote() << QString("match %1%2: pid %3 (own %4), %5 us, %6 rounds")
                                      .arg(i)
                                      .arg(withClientPid ? "" : " by 3006")
                                      .arg(matchedPid)
                                      .arg(GetCurrentProcessId())
                                      .arg(timeUs)
                                      .arg(rounds);

        if (matchedPid == GetCurrentProcessId()) {
            ++matchedCount;
        }

        resolver.join();
    }

    return matchedCount;
}

}

// Needs the administrator's rights
TEST(DnsEtwListenerTest, DISABLED_matchQueries)
{
    ASSERT_EQ(matchProbeQueries(/*withClientPid=*/true), 20);
    ASSERT_EQ(matchProbeQueries(/*withClientPid=*/false), 20);
}
