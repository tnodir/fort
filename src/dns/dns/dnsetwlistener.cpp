#include "dnsetwlistener.h"

#include <QLoggingCategory>
#include <QOperatingSystemVersion>
#include <QThread>
#include <QtEndian>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <evntcons.h>
#include <evntrace.h>
#include <tdh.h>
#include <windns.h>

// Declared for Windows 8+ only
#ifndef EVENT_TRACE_USE_MS_FLUSH_TIMER
#    define EVENT_TRACE_USE_MS_FLUSH_TIMER 0x00000010
#endif

namespace {

const QLoggingCategory LC("dns.etwListener");

// Microsoft-Windows-DNS-Client
inline constexpr GUID dnsClientProviderGuid = { 0x1c95126e, 0x7eea, 0x49a9,
    { 0xa3, 0xfe, 0xa3, 0x78, 0xb0, 0x3d, 0xdb, 0x4d } };

inline constexpr USHORT queryStartedEventId = 3006;
inline constexpr USHORT queryCompletedEventId = 3008;
inline constexpr USHORT querySentEventId = 3010;

// The name's buffer of the session's properties
inline constexpr int sessionNameSizeMax = 64;

struct SessionProperties
{
    EVENT_TRACE_PROPERTIES props;
    wchar_t name[sessionNameSizeMax];
};

SessionProperties makeSessionProperties()
{
    SessionProperties sp {};

    sp.props.Wnode.BufferSize = sizeof(SessionProperties);
    sp.props.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    sp.props.Wnode.ClientContext = 1; // QueryPerformanceCounter
    sp.props.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    sp.props.LoggerNameOffset = offsetof(SessionProperties, name);

    // Deliver the events soon: the programs connect right after the answer
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows8) {
        sp.props.LogFileMode |= EVENT_TRACE_USE_MS_FLUSH_TIMER;
        sp.props.FlushTimer = 100; // milliseconds
    } else {
        sp.props.FlushTimer = 1; // seconds
    }

    return sp;
}

void stopTraceSession(TRACEHANDLE handle, LPCWSTR sessionName)
{
    SessionProperties sp = makeSessionProperties();

    ControlTraceW(handle, sessionName, &sp.props, EVENT_TRACE_CONTROL_STOP);
}

ULONG startTraceSession(TRACEHANDLE &handle, LPCWSTR sessionName)
{
    SessionProperties sp = makeSessionProperties();

    const ULONG res = StartTraceW(&handle, sessionName, &sp.props);
    if (res != ERROR_ALREADY_EXISTS)
        return res;

    // The session of a crashed process
    stopTraceSession(/*handle=*/0, sessionName);

    sp = makeSessionProperties();

    return StartTraceW(&handle, sessionName, &sp.props);
}

// A FLUSH delivers the events of the buffers flushed by the previous one, else by the flush timer
ULONG flushTraceSessionTwice(TRACEHANDLE handle)
{
    SessionProperties sp = makeSessionProperties();

    const ULONG res = ControlTraceW(handle, nullptr, &sp.props, EVENT_TRACE_CONTROL_FLUSH);
    if (res != ERROR_SUCCESS)
        return res;

    sp = makeSessionProperties();

    return ControlTraceW(handle, nullptr, &sp.props, EVENT_TRACE_CONTROL_FLUSH);
}

qint64 performanceFrequency()
{
    static const qint64 frequency = [] {
        LARGE_INTEGER v;
        QueryPerformanceFrequency(&v);
        return v.QuadPart;
    }();

    return frequency;
}

qint64 performanceCounterToUs(qint64 counter)
{
    const qint64 frequency = performanceFrequency();

    return counter / frequency * 1000000 + counter % frequency * 1000000 / frequency;
}

void processTrace(TRACEHANDLE traceHandle)
{
    const ULONG res = ProcessTrace(&traceHandle, 1, nullptr, nullptr);

    if (res != ERROR_SUCCESS && res != ERROR_CANCELLED) {
        qCWarning(LC) << "ProcessTrace error:" << res;
    }
}

QByteArray eventProperty(PEVENT_RECORD event, const wchar_t *name)
{
    PROPERTY_DATA_DESCRIPTOR descriptor {};
    descriptor.PropertyName = ULONGLONG(name);
    descriptor.ArrayIndex = ULONG_MAX;

    ULONG size = 0;
    if (TdhGetPropertySize(event, 0, nullptr, 1, &descriptor, &size) != ERROR_SUCCESS)
        return {};

    QByteArray data(size, Qt::Uninitialized);

    if (TdhGetProperty(event, 0, nullptr, 1, &descriptor, size, PBYTE(data.data()))
            != ERROR_SUCCESS)
        return {};

    return data;
}

QString eventPropertyString(PEVENT_RECORD event, const wchar_t *name)
{
    const QByteArray data = eventProperty(event, name);

    const auto chars = reinterpret_cast<const wchar_t *>(data.constData());
    const size_t len = wcsnlen(chars, data.size() / sizeof(wchar_t));

    return QString::fromWCharArray(chars, qsizetype(len));
}

std::optional<quint32> eventPropertyUInt32(PEVENT_RECORD event, const wchar_t *name)
{
    const QByteArray data = eventProperty(event, name);
    if (data.size() != sizeof(quint32))
        return {};

    return qFromLittleEndian<quint32>(data.constData());
}

bool isAddressQueryType(quint32 queryType)
{
    return queryType == DNS_TYPE_A || queryType == DNS_TYPE_AAAA;
}

ULONG enableProvider(TRACEHANDLE sessionHandle, PENABLE_TRACE_PARAMETERS params)
{
    return EnableTraceEx2(sessionHandle, &dnsClientProviderGuid, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
            TRACE_LEVEL_INFORMATION, /*MatchAnyKeyword=*/0, /*MatchAllKeyword=*/0, /*Timeout=*/0,
            params);
}

struct EventIdsFilter
{
    EVENT_FILTER_EVENT_ID ids;
    USHORT moreIds[2]; // continue ids.Events
};

static_assert(offsetof(EventIdsFilter, moreIds)
        == offsetof(EVENT_FILTER_EVENT_ID, Events) + sizeof(USHORT));

// Of the completed queries, then of the sent and started ones
USHORT eventIdsCount(bool queryEvents, bool startedEvents)
{
    if (!queryEvents)
        return 1;

    return startedEvents ? 3 : 2;
}

// The provider writes several events per query: only the completed queries' ones are delivered,
// and the sent and started queries' ones when asked
ULONG enableProviderEvents(TRACEHANDLE sessionHandle, bool queryEvents, bool startedEvents)
{
    const USHORT count = eventIdsCount(queryEvents, startedEvents);

    EventIdsFilter eventIds {};
    eventIds.ids.FilterIn = TRUE;
    eventIds.ids.Count = count;
    eventIds.ids.Events[0] = queryCompletedEventId;
    eventIds.moreIds[0] = querySentEventId;
    eventIds.moreIds[1] = queryStartedEventId;

    EVENT_FILTER_DESCRIPTOR filterDesc {};
    filterDesc.Ptr = ULONGLONG(&eventIds);
    filterDesc.Size = ULONG(offsetof(EVENT_FILTER_EVENT_ID, Events) + count * sizeof(USHORT));
    filterDesc.Type = EVENT_FILTER_TYPE_EVENT_ID;

    ENABLE_TRACE_PARAMETERS params {};
    params.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
    params.EnableFilterDesc = &filterDesc;
    params.FilterDescCount = 1;

    if (enableProvider(sessionHandle, &params) == ERROR_SUCCESS)
        return ERROR_SUCCESS;

    // The events' filter is of Windows 8.1+
    return enableProvider(sessionHandle, /*params=*/nullptr);
}

}

DnsEtwListener::DnsEtwListener(const QString &sessionName, QObject *parent) :
    QObject(parent), m_sessionName(sessionName)
{
    Q_ASSERT(m_sessionName.size() < sessionNameSizeMax);
}

DnsEtwListener::~DnsEtwListener()
{
    close();
}

bool DnsEtwListener::setQueryEventsEnabled(bool v)
{
    m_queryEventsEnabled = v;

    if (m_sessionHandle == 0)
        return true; // on open

    return enableEvents();
}

bool DnsEtwListener::open()
{
    m_closing = false;

    if (!(startSession() && openTrace())) {
        close();
        return false;
    }

    setSessionLost(false);

    m_traceThread.reset(QThread::create(
            [this, traceHandle = TRACEHANDLE(m_traceHandle)] { runTrace(traceHandle); }));
    m_traceThread->start();

    startFlushes();

    return true;
}

void DnsEtwListener::close()
{
    m_closing = true;

    stopFlushes();
    stopSession();
    closeTrace();

    if (m_traceThread) {
        m_traceThread->wait();
        m_traceThread.reset();
    }

    m_startedEventsDropped = false;
}

void DnsEtwListener::requestFlush()
{
    {
        const std::lock_guard lock(m_flushMutex);
        m_flushRequested = true;
    }

    m_flushCondition.notify_one();
}

LPCWSTR DnsEtwListener::sessionName() const
{
    return reinterpret_cast<LPCWSTR>(m_sessionName.utf16());
}

qint64 DnsEtwListener::currentTimeUs()
{
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);

    return performanceCounterToUs(counter.QuadPart);
}

bool DnsEtwListener::startSession()
{
    TRACEHANDLE sessionHandle = 0;

    const ULONG res = startTraceSession(sessionHandle, sessionName());
    if (res != ERROR_SUCCESS) {
        qCWarning(LC) << "StartTrace error:" << res;
        return false;
    }

    m_sessionHandle = sessionHandle;

    return enableEvents();
}

void DnsEtwListener::stopSession()
{
    if (m_sessionHandle == 0)
        return;

    stopTraceSession(m_sessionHandle, sessionName());
    m_sessionHandle = 0;
}

bool DnsEtwListener::enableEvents()
{
    const std::lock_guard lock(m_eventsMutex);

    const ULONG res = enableProviderEvents(
            m_sessionHandle, m_queryEventsEnabled, /*startedEvents=*/!m_startedEventsDropped);

    if (res != ERROR_SUCCESS) {
        qCWarning(LC) << "EnableTrace error:" << res;
        return false;
    }

    return true;
}

bool DnsEtwListener::openTrace()
{
    EVENT_TRACE_LOGFILEW logFile {};
    logFile.LoggerName = const_cast<LPWSTR>(sessionName());
    // The events' timestamps of QueryPerformanceCounter(), else of the system time
    logFile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD
            | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
    logFile.EventRecordCallback = &DnsEtwListener::onEventRecord;
    logFile.Context = this;

    const TRACEHANDLE traceHandle = OpenTraceW(&logFile);

    if (traceHandle == INVALID_PROCESSTRACE_HANDLE) {
        qCWarning(LC) << "OpenTrace error:" << GetLastError();
        return false;
    }

    m_traceHandle = traceHandle;

    return true;
}

void DnsEtwListener::closeTrace()
{
    if (m_traceHandle == 0)
        return;

    CloseTrace(m_traceHandle);
    m_traceHandle = 0;
}

void DnsEtwListener::runTrace(quint64 traceHandle)
{
    processTrace(traceHandle);

    if (m_closing)
        return;

    qCWarning(LC) << "Trace session stopped";

    setSessionLost(true);
}

// The flush requested while reopened is kept for the waiting queries
void DnsEtwListener::startFlushes()
{
    m_flushesStopping = false;

    m_flushThread.reset(QThread::create(
            [this, sessionHandle = TRACEHANDLE(m_sessionHandle)] { runFlushes(sessionHandle); }));
    m_flushThread->start();
}

void DnsEtwListener::stopFlushes()
{
    if (!m_flushThread)
        return;

    {
        const std::lock_guard lock(m_flushMutex);
        m_flushesStopping = true;
    }

    m_flushCondition.notify_one();

    m_flushThread->wait();
    m_flushThread.reset();
}

bool DnsEtwListener::waitFlushRequest()
{
    std::unique_lock lock(m_flushMutex);

    m_flushCondition.wait(lock, [&] { return m_flushRequested || m_flushesStopping; });

    m_flushRequested = false;

    return !m_flushesStopping;
}

void DnsEtwListener::runFlushes(quint64 sessionHandle)
{
    bool startedEventsFiltered = false;

    while (waitFlushRequest()) {
        flushSession(sessionHandle);

        emit flushed();

        // Not on the trace's thread
        if (!startedEventsFiltered && m_startedEventsDropped) {
            startedEventsFiltered = true;
            enableEvents();
        }
    }
}

void DnsEtwListener::flushSession(quint64 sessionHandle)
{
    const ULONG res = flushTraceSessionTwice(sessionHandle);
    if (res == ERROR_SUCCESS)
        return;

    if (!m_sessionLost) {
        qCWarning(LC) << "Flush error:" << res;
    }

    setSessionLost(true);
}

void DnsEtwListener::setSessionLost(bool v)
{
    if (m_sessionLost.exchange(v) != v) {
        emit sessionLostChanged();
    }
}

void DnsEtwListener::processEvent(PEVENT_RECORD event)
{
    switch (event->EventHeader.EventDescriptor.Id) {
    case queryCompletedEventId: {
        processAnswerEvent(event);
    } break;
    case queryStartedEventId:
    case querySentEventId: {
        processQueryEvent(event);
    } break;
    }
}

void DnsEtwListener::processAnswerEvent(PEVENT_RECORD event)
{
    if (eventPropertyUInt32(event, L"QueryStatus") != quint32(ERROR_SUCCESS))
        return; // failed query

    const quint32 queryType = eventPropertyUInt32(event, L"QueryType").value_or(0);
    if (!isAddressQueryType(queryType))
        return;

    DnsClientAnswer answer;
    answer.setProcessId(event->EventHeader.ProcessId);
    answer.setName(eventPropertyString(event, L"QueryName"));
    answer.readQueryResults(eventPropertyString(event, L"QueryResults"));

    if (answer.addresses().isEmpty())
        return;

    emit answerReceived(answer);
}

void DnsEtwListener::processQueryEvent(PEVENT_RECORD event)
{
    // Without the events' filter all are delivered
    if (!m_queryEventsEnabled)
        return;

    const EVENT_HEADER &header = event->EventHeader;
    const bool isSent = (header.EventDescriptor.Id == querySentEventId);

    // Written before the provider's filter dropped them
    if (!isSent && m_startedEventsDropped)
        return;

    const DnsQueryEvent queryEvent = {
        .isSent = isSent,
        .type = quint16(eventPropertyUInt32(event, L"QueryType").value_or(0)),
        .pid = isSent ? sentEventPid(event) : quint32(header.ProcessId),
        .timeUs = performanceCounterToUs(header.TimeStamp.QuadPart),
        .name = eventPropertyString(event, L"QueryName"),
    };

    emit queryEventReceived(queryEvent);
}

// By the property's presence, not the build: Windows 10 has no ClientPID
quint32 DnsEtwListener::sentEventPid(PEVENT_RECORD event)
{
    const std::optional<quint32> clientPid = eventPropertyUInt32(event, L"ClientPID");
    if (!clientPid)
        return 0;

    if (!m_startedEventsKept) {
        m_startedEventsDropped = true;
    }

    return *clientPid;
}

void DnsEtwListener::onEventRecord(PEVENT_RECORD event)
{
    auto listener = static_cast<DnsEtwListener *>(event->UserContext);

    listener->processEvent(event);
}
