#include "proxyrelayloop.h"

#include <QLoggingCategory>

#include <algorithm>

#include "proxyrelay.h"
#include "proxyrelayconn.h"
#include "proxyrelaytcplistener.h"
#include "proxyrelayudplistener.h"

namespace {

const QLoggingCategory LC("proxy.relayLoop");

inline constexpr ULONG_PTR stopKey = 1;
inline constexpr ULONG_PTR proxiesChangedKey = 2;
inline constexpr ULONG_PTR listenerAddedKey = 3; // the completion's bytes: the listener's index

inline constexpr int defaultHandshakeTimeout = 30 * 1000;
inline constexpr int postRetryTimeout = 1000;
inline constexpr int postRetryMaxCount = 10;

inline constexpr int defaultUdpAssocsMaxCount = 512;

inline constexpr int relayBufferSize = 64 * 1024;

inline constexpr quint64 noDeadline = ~quint64(0);

// Empty when stopped: of the stopKey's or of the port closed by stop()
QString completionErrorString(int error)
{
    if (error == 0 || error == ERROR_ABANDONED_WAIT_0)
        return {};

    return QString("Completion error: %1").arg(error);
}

int listenerIndex(bool isIPv6, bool isUdp)
{
    return (isUdp ? 2 : 0) + (isIPv6 ? 1 : 0);
}

bool loadExtension(SOCKET socket, GUID guid, void *func, int funcSize)
{
    DWORD bytes = 0;

    return WSAIoctl(socket, SIO_GET_EXTENSION_FUNCTION_POINTER, &guid, sizeof(guid), func, funcSize,
                   &bytes, nullptr, nullptr)
            == 0;
}

}

ProxyRelayLoop::ProxyRelayLoop(ProxyRelay *relay) :
    m_handshakeTimeout(defaultHandshakeTimeout),
    m_udpAssocsMaxCount(defaultUdpAssocsMaxCount),
    m_postRetryDeadline(noDeadline),
    m_relay(relay),
    m_relayBuffer(relayBufferSize, Qt::Uninitialized)
{
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
}

ProxyRelayLoop::~ProxyRelayLoop()
{
    stop();

    WSACleanup();
}

int ProxyRelayLoop::recvRelay(SOCKET socket, int maxSize)
{
    return recv(socket, m_relayBuffer.data(), qMin(maxSize, int(m_relayBuffer.size())), 0);
}

bool ProxyRelayLoop::listen(bool isIPv6, bool isUdp, quint16 port)
{
    if (isFailed())
        return false; // its thread has exited: errorString() is of the failure

    const int index = listenerIndex(isIPv6, isUdp);

    if (m_listenPorts[index] != 0) {
        setErrorString("Already listening");
        return false;
    }

    std::unique_ptr<ProxyRelayListener> listener(createListener(isUdp));

    if (!listener->listen(isIPv6, port)) {
        setErrorString(QString("Listen error: %1").arg(WSAGetLastError()));
        return false;
    }

    if (isRunning()) {
        if (!postListener(index, listener.get()))
            return false;
    } else {
        addListener(index, listener.get());
    }

    m_listenPorts[index] = listener->port();
    listener.release();

    return true;
}

quint16 ProxyRelayLoop::listenPort(bool isIPv6, bool isUdp) const
{
    return m_listenPorts[listenerIndex(isIPv6, isUdp)];
}

bool ProxyRelayLoop::start()
{
    if (isRunning())
        return true;

    if (!setupIo()) {
        stop();
        return false;
    }

    m_thread.reset(QThread::create([this] { run(); }));
    m_thread->start();

    return true;
}

void ProxyRelayLoop::stop()
{
    if (m_thread) {
        stopThread();
    } else {
        shutdownIos();
    }

    deleteAddedListeners();
    closeIocp();

    std::fill(std::begin(m_listenPorts), std::end(m_listenPorts), 0);

    m_failed = false;

    m_postRetryCount = 0;
    m_postRetryDeadline = noDeadline;
}

void ProxyRelayLoop::stopThread()
{
    if (!PostQueuedCompletionStatus(m_iocp, 0, stopKey, nullptr)) {
        qCWarning(LC) << "Stop post error:" << GetLastError();

        // Its wait fails with ERROR_ABANDONED_WAIT_0
        closeIocp();
    }

    m_thread->wait();
    m_thread.reset();
}

void ProxyRelayLoop::postProxiesChanged()
{
    if (!m_thread)
        return;

    if (!PostQueuedCompletionStatus(m_iocp, 0, proxiesChangedKey, nullptr)) {
        qCWarning(LC) << "Proxies change post error:" << GetLastError();
    }
}

bool ProxyRelayLoop::associate(SOCKET socket)
{
    return CreateIoCompletionPort(HANDLE(socket), m_iocp, 0, 0) != nullptr;
}

void ProxyRelayLoop::addIo(ProxyRelayIo *io)
{
    m_ios.insert(io);
}

void ProxyRelayLoop::addConn(SOCKET client)
{
    auto conn = new ProxyRelayConn(this, client);
    addIo(conn);

    conn->start();

    checkIoDone(conn);
}

void ProxyRelayLoop::checkIoDone(ProxyRelayIo *io)
{
    if (!io->isDone())
        return;

    m_ios.erase(io);

    for (ProxyRelayListener *&listener : m_listeners) {
        if (listener == io) {
            listener = nullptr;
        }
    }

    delete io;
}

ProxyRelayLoop::Timers::iterator ProxyRelayLoop::startTimer(ProxyRelayProxyConn *conn, int msec)
{
    return m_timers.insert({ GetTickCount64() + msec, conn });
}

void ProxyRelayLoop::stopTimer(Timers::iterator timer)
{
    m_timers.erase(timer);
}

void ProxyRelayLoop::startPostRetry()
{
    if (m_postRetryDeadline == noDeadline) {
        m_postRetryDeadline = GetTickCount64() + postRetryTimeout;
    }
}

bool ProxyRelayLoop::setupIo()
{
    if (!setupIocp())
        return false;

    return loadExtensions() && startListeners();
}

bool ProxyRelayLoop::setupIocp()
{
    m_iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    if (!m_iocp) {
        setErrorString(QString("Completion port error: %1").arg(GetLastError()));
        return false;
    }

    return true;
}

void ProxyRelayLoop::closeIocp()
{
    if (!m_iocp)
        return;

    CloseHandle(m_iocp);
    m_iocp = nullptr;
}

bool ProxyRelayLoop::loadExtensions()
{
    SOCKET tcpSocket = ProxyRelayUtil::createSocket(AF_INET);
    SOCKET udpSocket = ProxyRelayUtil::createSocket(AF_INET, SOCK_DGRAM);

    const bool ok = loadExtension(tcpSocket, WSAID_ACCEPTEX, &m_acceptEx, sizeof(m_acceptEx))
            && loadExtension(tcpSocket, WSAID_CONNECTEX, &m_connectEx, sizeof(m_connectEx))
            && loadExtension(udpSocket, WSAID_WSARECVMSG, &m_wsaRecvMsg, sizeof(m_wsaRecvMsg));

    if (!ok) {
        setErrorString(QString("Extensions error: %1").arg(WSAGetLastError()));
    }

    ProxyRelayUtil::closeSocket(tcpSocket);
    ProxyRelayUtil::closeSocket(udpSocket);

    return ok;
}

ProxyRelayListener *ProxyRelayLoop::createListener(bool isUdp)
{
    if (isUdp) {
        return new ProxyRelayUdpListener(this);
    }

    return new ProxyRelayTcpListener(this);
}

void ProxyRelayLoop::addListener(int index, ProxyRelayListener *listener)
{
    m_listeners[index] = listener;

    addIo(listener);
}

// The listener of the running loop: added by processListenerAdded()
bool ProxyRelayLoop::postListener(int index, ProxyRelayListener *listener)
{
    if (!associate(listener->socket())) {
        setErrorString(QString("Listener association error: %1").arg(GetLastError()));
        return false;
    }

    m_addedListeners[index] = listener;

    if (!PostQueuedCompletionStatus(m_iocp, DWORD(index), listenerAddedKey, nullptr)) {
        m_addedListeners[index] = nullptr;

        setErrorString(QString("Listener post error: %1").arg(GetLastError()));
        return false;
    }

    return true;
}

bool ProxyRelayLoop::startListeners()
{
    for (ProxyRelayListener *listener : m_listeners) {
        if (!listener)
            continue;

        if (!(associate(listener->socket()) && listener->start())) {
            setErrorString(QString("Listener start error: %1").arg(WSAGetLastError()));
            return false;
        }
    }

    return true;
}

void ProxyRelayLoop::run()
{
    const QString errorString = processCompletions();

    shutdownIos();

    if (!errorString.isEmpty()) {
        m_failedErrorString = errorString;
        qCWarning(LC) << m_failedErrorString;

        m_failed = true;
        m_relay->loopFailed();
    }
}

// Returns the failure's text, empty when stopped
QString ProxyRelayLoop::processCompletions()
{
    for (;;) {
        DWORD bytes = 0;
        ULONG_PTR key = 0;
        OVERLAPPED *overlapped = nullptr;

        const bool ok = GetQueuedCompletionStatus(m_iocp, &bytes, &key, &overlapped, waitTimeout());
        const int error = ok ? 0 : GetLastError();

        if (overlapped) {
            processCompletion(overlapped, bytes, error);
        } else if (key == proxiesChangedKey) {
            processProxiesChanged();
        } else if (key == listenerAddedKey) {
            processListenerAdded(int(bytes));
        } else if (error != WAIT_TIMEOUT) {
            return completionErrorString(error); // empty of the stopKey's
        }

        // Steady completions may never let the wait time out
        expireTimers();

        if (!retryPosts())
            return "Listeners' post retries failed";
    }
}

quint64 ProxyRelayLoop::nextDeadline() const
{
    const quint64 timerDeadline = m_timers.empty() ? noDeadline : m_timers.begin()->first;

    return qMin(timerDeadline, m_postRetryDeadline);
}

DWORD ProxyRelayLoop::waitTimeout() const
{
    const quint64 deadline = nextDeadline();
    if (deadline == noDeadline)
        return INFINITE;

    const quint64 now = GetTickCount64();

    return (deadline > now) ? DWORD(deadline - now) : 0;
}

void ProxyRelayLoop::processCompletion(OVERLAPPED *overlapped, DWORD bytes, int error)
{
    auto op = static_cast<ProxyRelayOp *>(overlapped);
    ProxyRelayIo *io = op->io;

    io->completeOp(op, bytes, error);

    checkIoDone(io);
}

void ProxyRelayLoop::processProxiesChanged()
{
    const auto ios = m_ios;

    for (ProxyRelayIo *io : ios) {
        io->proxiesChanged();
        checkIoDone(io);
    }

    for (ProxyRelayListener *listener : m_listeners) {
        if (listener) {
            listener->proxiesChangeDone();
        }
    }
}

void ProxyRelayLoop::processListenerAdded(int index)
{
    ProxyRelayListener *listener = std::exchange(m_addedListeners[index], nullptr);

    addListener(index, listener);

    // Its failed posts are retried
    listener->start();
}

void ProxyRelayLoop::expireTimers()
{
    const quint64 now = GetTickCount64();

    while (!m_timers.empty()) {
        const auto timer = m_timers.begin();
        if (timer->first > now)
            break;

        ProxyRelayProxyConn *conn = timer->second;

        // Stops its timer
        conn->timerExpired();

        checkIoDone(conn);
    }
}

// Returns false when the posts keep failing
bool ProxyRelayLoop::retryPosts()
{
    if (m_postRetryDeadline > GetTickCount64())
        return true;

    m_postRetryDeadline = noDeadline;

    for (ProxyRelayListener *listener : m_listeners) {
        if (listener) {
            listener->postIdleOps();
        }
    }

    // A failed post has started the next retry
    if (m_postRetryDeadline == noDeadline) {
        m_postRetryCount = 0;
        return true;
    }

    return ++m_postRetryCount < postRetryMaxCount;
}

void ProxyRelayLoop::shutdownIos()
{
    const auto ios = m_ios;

    for (ProxyRelayIo *io : ios) {
        io->close();
        checkIoDone(io);
    }

    // Wait for the closed sockets' pending operations
    while (!m_ios.empty()) {
        DWORD bytes = 0;
        ULONG_PTR key = 0;
        OVERLAPPED *overlapped = nullptr;

        const bool ok = GetQueuedCompletionStatus(m_iocp, &bytes, &key, &overlapped, INFINITE);

        // Posted by stop(), postProxiesChanged() or listen() while shutting down the failed loop
        if (ok && !overlapped)
            continue;

        if (!overlapped) {
            qCWarning(LC) << "Completion error on shutdown:" << GetLastError();

            abandonIos();
            break;
        }

        processCompletion(overlapped, bytes, ok ? 0 : GetLastError());
    }
}

// Their sockets are closed, but their cancelled operations may still complete into their
// OVERLAPPEDs without the completion port: leaked
void ProxyRelayLoop::abandonIos()
{
    m_ios.clear();

    std::fill(std::begin(m_listeners), std::end(m_listeners), nullptr);
}

// Posted to the failed loop
void ProxyRelayLoop::deleteAddedListeners()
{
    for (ProxyRelayListener *&listener : m_addedListeners) {
        delete std::exchange(listener, nullptr);
    }
}

void ProxyRelayLoop::setErrorString(const QString &text)
{
    m_errorString = text;

    qCWarning(LC) << text;
}
