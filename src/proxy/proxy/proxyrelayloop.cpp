#include "proxyrelayloop.h"

#include <QLoggingCategory>

#include "proxyrelayconn.h"
#include "proxyrelaylistener.h"

namespace {

const QLoggingCategory LC("proxy.relayLoop");

inline constexpr ULONG_PTR stopKey = 1;

inline constexpr int defaultHandshakeTimeout = 30 * 1000;
inline constexpr int acceptRetryTimeout = 1000;

inline constexpr quint64 noDeadline = ~quint64(0);

bool loadExtension(SOCKET socket, GUID guid, void *func, int funcSize)
{
    DWORD bytes = 0;

    return WSAIoctl(socket, SIO_GET_EXTENSION_FUNCTION_POINTER, &guid, sizeof(guid), func, funcSize,
                   &bytes, nullptr, nullptr)
            == 0;
}

}

ProxyRelayLoop::ProxyRelayLoop(ProxyRelay *relay) :
    m_handshakeTimeout(defaultHandshakeTimeout), m_acceptRetryDeadline(noDeadline), m_relay(relay)
{
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
}

ProxyRelayLoop::~ProxyRelayLoop()
{
    stop();

    WSACleanup();
}

bool ProxyRelayLoop::listen(bool isIPv6, quint16 port)
{
    ProxyRelayListener *&listener = m_listeners[isIPv6 ? 1 : 0];

    if (isRunning() || listener) {
        setErrorString("Already listening");
        return false;
    }

    auto newListener = std::make_unique<ProxyRelayListener>(this);

    if (!newListener->listen(isIPv6, port)) {
        setErrorString(QString("Listen error: %1").arg(WSAGetLastError()));
        return false;
    }

    listener = newListener.release();
    m_ios.insert(listener);

    return true;
}

quint16 ProxyRelayLoop::listenPort(bool isIPv6) const
{
    const ProxyRelayListener *listener = m_listeners[isIPv6 ? 1 : 0];

    return listener ? listener->port() : 0;
}

bool ProxyRelayLoop::start()
{
    if (isRunning())
        return true;

    if (!setupIo()) {
        shutdownIos();
        closeIocp();
        return false;
    }

    m_thread.reset(QThread::create([this] { run(); }));
    m_thread->start();

    return true;
}

void ProxyRelayLoop::stop()
{
    if (m_thread) {
        PostQueuedCompletionStatus(m_iocp, 0, stopKey, nullptr);

        m_thread->wait();
        m_thread.reset();
    } else {
        shutdownIos();
    }

    deleteIos();
    closeIocp();

    m_acceptRetryDeadline = noDeadline;
}

bool ProxyRelayLoop::associate(SOCKET socket)
{
    return CreateIoCompletionPort(HANDLE(socket), m_iocp, 0, 0) != nullptr;
}

void ProxyRelayLoop::addConn(SOCKET client)
{
    auto conn = new ProxyRelayConn(this, client);
    m_ios.insert(conn);

    conn->start();

    checkIoDone(conn);
}

ProxyRelayLoop::HandshakeTimers::iterator ProxyRelayLoop::startHandshakeTimer(ProxyRelayConn *conn)
{
    // The same timeout keeps the list ordered by the deadline
    const quint64 deadline = GetTickCount64() + m_handshakeTimeout;

    return m_handshakeTimers.insert(m_handshakeTimers.end(), { deadline, conn });
}

void ProxyRelayLoop::stopHandshakeTimer(HandshakeTimers::iterator timer)
{
    m_handshakeTimers.erase(timer);
}

void ProxyRelayLoop::startAcceptRetry()
{
    if (m_acceptRetryDeadline == noDeadline) {
        m_acceptRetryDeadline = GetTickCount64() + acceptRetryTimeout;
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
    SOCKET socket = ProxyRelayUtil::createSocket(AF_INET);

    const bool ok = loadExtension(socket, WSAID_ACCEPTEX, &m_acceptEx, sizeof(m_acceptEx))
            && loadExtension(socket, WSAID_CONNECTEX, &m_connectEx, sizeof(m_connectEx));

    if (!ok) {
        setErrorString(QString("Extensions error: %1").arg(WSAGetLastError()));
    }

    ProxyRelayUtil::closeSocket(socket);

    return ok;
}

bool ProxyRelayLoop::startListeners()
{
    for (ProxyRelayListener *listener : m_listeners) {
        if (!listener)
            continue;

        if (!(associate(listener->socket()) && listener->start())) {
            setErrorString(QString("Accept error: %1").arg(WSAGetLastError()));
            return false;
        }
    }

    return true;
}

void ProxyRelayLoop::run()
{
    for (;;) {
        DWORD bytes = 0;
        ULONG_PTR key = 0;
        OVERLAPPED *overlapped = nullptr;

        const bool ok = GetQueuedCompletionStatus(m_iocp, &bytes, &key, &overlapped, waitTimeout());
        const int error = ok ? 0 : GetLastError();

        if (overlapped) {
            processCompletion(overlapped, bytes, error);
        } else if (error != WAIT_TIMEOUT) {
            if (key != stopKey) {
                qCWarning(LC) << "Completion error:" << error;
            }
            break;
        }

        // Steady completions may never let the wait time out
        expireHandshakes();
        retryAccepts();
    }

    shutdownIos();
}

quint64 ProxyRelayLoop::nextDeadline() const
{
    const quint64 handshakeDeadline =
            m_handshakeTimers.empty() ? noDeadline : m_handshakeTimers.front().deadline;

    return qMin(handshakeDeadline, m_acceptRetryDeadline);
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

void ProxyRelayLoop::expireHandshakes()
{
    const quint64 now = GetTickCount64();

    while (!m_handshakeTimers.empty()) {
        const HandshakeTimer &timer = m_handshakeTimers.front();
        if (timer.deadline > now)
            break;

        ProxyRelayConn *conn = timer.conn;

        // Stops its timer
        conn->handshakeTimedOut();

        checkIoDone(conn);
    }
}

void ProxyRelayLoop::retryAccepts()
{
    if (m_acceptRetryDeadline > GetTickCount64())
        return;

    m_acceptRetryDeadline = noDeadline;

    for (ProxyRelayListener *listener : m_listeners) {
        if (listener) {
            listener->postIdleAccepts();
        }
    }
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

        if (!overlapped) {
            qCWarning(LC) << "Completion error on shutdown:" << GetLastError();
            break;
        }

        processCompletion(overlapped, bytes, ok ? 0 : GetLastError());
    }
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

void ProxyRelayLoop::deleteIos()
{
    for (ProxyRelayIo *io : m_ios) {
        delete io;
    }
    m_ios.clear();

    m_listeners[0] = m_listeners[1] = nullptr;
}

void ProxyRelayLoop::setErrorString(const QString &text)
{
    m_errorString = text;

    qCWarning(LC) << text;
}
