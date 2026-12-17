#ifndef DNSETWLISTENER_H
#define DNSETWLISTENER_H

#include <QObject>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>

#include "dnsclientanswer.h"
#include "dnsqueryevent.h"

QT_FORWARD_DECLARE_CLASS(QThread)

struct _EVENT_RECORD;

// Receives the DNS Client's answers to the processes' queries by the ETW events of the
// Microsoft-Windows-DNS-Client provider, on the trace's thread. When enabled, also the events of
// the queries started by the processes and sent to the servers, delivered at once by the flushes'
// rounds on request. A sent event having its process (Windows 11) drops the started ones till the
// close
class DnsEtwListener : public QObject
{
    Q_OBJECT

public:
    // A test's session runs beside the service's one by another name
    explicit DnsEtwListener(
            const QString &sessionName = "FortFirewallDns", QObject *parent = nullptr);
    ~DnsEtwListener() override;
    Q_DISABLE_COPY_MOVE(DnsEtwListener)

    bool isOpened() const { return m_traceThread != nullptr; }

    // The session is stopped by another process (the trace ended or a flushes' round failed), till
    // the next open
    bool isSessionLost() const { return m_sessionLost; }

    // Retried when failed
    bool setQueryEventsEnabled(bool v);

    // Of the tests: the started events are kept with the sent events' processes too
    void setStartedEventsKept(bool v) { m_startedEventsKept = v; }

    bool open();
    void close();

    // Thread-safe: one flushes' round for the requests made before it starts, while opened or by
    // the next open
    void requestFlush();

    // The events' clock
    static qint64 currentTimeUs();

signals:
    void answerReceived(const DnsClientAnswer &answer);

    void queryEventReceived(const DnsQueryEvent &event);

    // On the flushes' thread: the round requested is done, the events written before it are
    // delivered (~0.1 ms a round), but the trace's thread may still process them (up to 0.6 ms)
    void flushed();

    // On the trace's or the flushes' thread when lost, by open() when restored
    void sessionLostChanged();

private:
    const wchar_t *sessionName() const;

    bool startSession();
    void stopSession();

    bool enableEvents();

    bool openTrace();
    void closeTrace();

    void runTrace(quint64 traceHandle);

    void startFlushes();
    void stopFlushes();

    bool waitFlushRequest();
    void runFlushes(quint64 sessionHandle);
    void flushSession(quint64 sessionHandle);

    void setSessionLost(bool v);

    void processEvent(_EVENT_RECORD *event);
    void processAnswerEvent(_EVENT_RECORD *event);
    void processQueryEvent(_EVENT_RECORD *event);
    quint32 sentEventPid(_EVENT_RECORD *event);

    // Called on the trace's thread
    static void __stdcall onEventRecord(_EVENT_RECORD *event);

private:
    std::atomic<bool> m_queryEventsEnabled = false;
    std::atomic<bool> m_startedEventsDropped = false; // the sent events have their processes
    std::atomic<bool> m_closing = false; // the trace ends by close()
    std::atomic<bool> m_sessionLost = false;

    bool m_startedEventsKept = false;
    bool m_flushRequested = false;
    bool m_flushesStopping = false;

    quint64 m_sessionHandle = 0;
    quint64 m_traceHandle = 0;

    QString m_sessionName;

    std::unique_ptr<QThread> m_traceThread;
    std::unique_ptr<QThread> m_flushThread;

    std::mutex m_eventsMutex; // of the provider's events, enabled by the flushes' thread too
    std::mutex m_flushMutex;
    std::condition_variable m_flushCondition;
};

#endif // DNSETWLISTENER_H
