#include "controlworker.h"

#include <QDataStream>
#include <QDeadlineTimer>
#include <QLocalSocket>
#include <QLoggingCategory>
#include <QTimer>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <util/processinfo.h>
#include <util/startuputil.h>

#include <limits>

namespace {

const QLoggingCategory LC("controlWorker");

inline constexpr int commandMaxArgs = 64;
static_assert(commandMaxArgs <= std::numeric_limits<qint8>::max()); // the count's type
inline constexpr int commandArgMaxSize = 4 * 1024;

inline bool isResultCommand(Control::Command command)
{
    return command >= Control::Rpc_Result_Ok && command <= Control::Rpc_Result_PasswordWait;
}

quint32 nextWorkerId()
{
    static quint32 g_workerId = 0;
    return ++g_workerId;
}

bool buildArgsData(QByteArray &buffer, const QVariantList &args, bool &compressed)
{
    const int argsCount = args.count();
    if (argsCount == 0)
        return true;

    if (argsCount > commandMaxArgs) {
        qCWarning(LC) << "Bad build args count:" << argsCount;
        return false;
    }

    QByteArray data;
    {
        QDataStream stream(&data, QDataStream::WriteOnly);

        stream << qint8(argsCount);

        for (const auto &arg : args) {
            stream << arg;
        }
    }

    compressed = (data.size() > 128);
    buffer = compressed ? qCompress(data) : std::move(data);

    return true;
}

bool parseArgsData(const QByteArray &buffer, QVariantList &args, bool compressed)
{
    if (buffer.isEmpty())
        return true;

    const QByteArray data = compressed ? qUncompress(buffer) : buffer;

    QDataStream stream(data);

    qint8 argsCount;
    stream >> argsCount;

    if (argsCount > commandMaxArgs) {
        qCWarning(LC) << "Bad parse args count:" << argsCount;
        return false;
    }

    while (--argsCount >= 0) {
        QVariant arg;
        stream >> arg;

        args.append(arg);
    }

    return true;
}

}

ControlWorker::ControlWorker(QLocalSocket *socket, QObject *parent) :
    QObject(parent), m_id(nextWorkerId()), m_socket(socket)
{
}

bool ControlWorker::isConnected() const
{
    return socket()->state() == QLocalSocket::ConnectedState;
}

bool ControlWorker::checkConnected() const
{
    waitForRead(/*msecs=*/0);

    return isConnected();
}

QString ControlWorker::errorString() const
{
    return socket()->errorString();
}

quint32 ControlWorker::serverProcessId() const
{
    ULONG pid = 0;

    return GetNamedPipeServerProcessId(HANDLE(socket()->socketDescriptor()), &pid) ? pid : 0;
}

void ControlWorker::setupForAsync()
{
    connect(socket(), &QLocalSocket::errorOccurred, this,
            [&](QLocalSocket::LocalSocketError socketError) {
                if (!m_isReconnecting && socketError != QLocalSocket::PeerClosedError) {
                    qCWarning(LC) << "Client error:" << id() << socketError << errorString();
                }
                close();
            });
    connect(socket(), &QLocalSocket::connected, this, &ControlWorker::onConnected);
    connect(socket(), &QLocalSocket::disconnected, this, &ControlWorker::onDisconnected);
    connect(socket(), &QLocalSocket::readyRead, this, &ControlWorker::processRequest);
}

void ControlWorker::closeForAsync()
{
    socket()->disconnect(this);
}

void ControlWorker::setServerName(const QString &v)
{
    m_serverName = v;
}

bool ControlWorker::connectToServer()
{
    clearRequest(); // read partially from the lost connection

    socket()->connectToServer(serverName());

    if (!socket()->waitForConnected(100)) {
        if (!m_isReconnecting) {
            qCWarning(LC) << "Connection error:" << socket()->state() << socket()->errorString();
        }
        return false;
    }

    return true;
}

bool ControlWorker::reconnectToServer()
{
    if (m_isReconnecting)
        return false;

    m_isReconnecting = true;

    close();

    bool connectedToServer;

    int reconnectCount = 3;
    do {
        connectedToServer = connectToServer();
        if (connectedToServer)
            break;
    } while (--reconnectCount > 0);

    m_isReconnecting = false;

    if (!connectedToServer) {
        startReconnectTimer();
    }

    return connectedToServer;
}

void ControlWorker::close()
{
    socket()->abort();
    socket()->close();
}

void ControlWorker::onConnected()
{
    if (!checkServerTrusted()) {
        close();
        return;
    }

    stopReconnectTimer();

    emit connected();
}

void ControlWorker::onDisconnected()
{
    if (m_processing > 0)
        return;

    if (isTryReconnect() && reconnectToServer())
        return;

    emit disconnected();

    startReconnectTimer();
}

void ControlWorker::startReconnectTimer()
{
    if (!isTryReconnect())
        return;

    if (!m_reconnectTimer) {
        m_reconnectTimer = new QTimer(this);
        m_reconnectTimer->setInterval(1000);

        connect(m_reconnectTimer, &QTimer::timeout, this, &ControlWorker::reconnectToServer);
    }

    m_reconnectTimer->start();
}

void ControlWorker::stopReconnectTimer()
{
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
}

QByteArray ControlWorker::buildCommandData(
        Control::Command command, quint32 requestId, const QVariantList &args)
{
    QByteArray data;
    bool compressed = false;
    if (!buildArgsData(data, args, compressed))
        return {};

    RequestHeader request(command, compressed, data.size(), requestId);

    QByteArray buffer;
    buffer.append((const char *) &request, sizeof(RequestHeader));
    buffer.append(data);

    return buffer;
}

bool ControlWorker::sendCommandData(const QByteArray &commandData)
{
    Q_ASSERT(!commandData.isEmpty());

    if (commandData.size() > qsizetype(sizeof(RequestHeader) + dataMaxSize)) {
        qCWarning(LC) << "Too large data to send:" << id() << commandData.size();
        return false;
    }

    const int bytesSent = socket()->write(commandData);
    if (bytesSent != commandData.size()) {
        if (bytesSent < 0) {
            qCWarning(LC) << "Send error:" << id() << errorString();
        } else {
            qCWarning(LC) << "Sent partial:" << id() << bytesSent << commandData.size();
        }
        return false;
    }

    socket()->flush();

    return true;
}

bool ControlWorker::sendCommand(Control::Command command, const QVariantList &args)
{
    return sendRequest(command, ++m_lastRequestId, args);
}

bool ControlWorker::postCommand(Control::Command command, const QVariantList &args)
{
    if (!sendCommand(command, args))
        return false;

    waitForSent();

    return true;
}

bool ControlWorker::sendResult(quint32 requestId, bool ok, const QVariantList &args)
{
    return sendRequest(ok ? Control::Rpc_Result_Ok : Control::Rpc_Result_Error, requestId, args);
}

bool ControlWorker::sendPasswordWait(quint32 requestId)
{
    return sendRequest(Control::Rpc_Result_PasswordWait, requestId, {});
}

bool ControlWorker::waitResult(const Control::Command &resultCommand, int msecs)
{
    m_isWaitingResult = true;

    const bool ok = waitResultRead(resultCommand, msecs);

    m_isWaitingResult = false;

    return ok;
}

bool ControlWorker::waitCommandResult(Control::Command &resultCommand, int msecs)
{
    if (!waitResult(resultCommand, msecs))
        return false;

    // The result may be read already together with the message
    if (resultCommand != Control::Rpc_Result_PasswordWait)
        return true;

    resultCommand = Control::CommandNone;

    return waitResult(resultCommand, msecs + passwordWaitMsecs / resultWaitCount);
}

void ControlWorker::processDeferredRequests()
{
    // A request's processing may wait for another result and defer more requests
    while (!m_deferredRequests.isEmpty()) {
        const DeferredRequest r = m_deferredRequests.takeFirst();

        emit requestReady(r.command, r.requestId, r.args);
    }
}

bool ControlWorker::isServerTrusted() const
{
    if (serverTrust() == TrustAnyServer)
        return true;

    const quint32 pid = serverProcessId();
    if (pid == 0)
        return false;

    return (serverTrust() == TrustServiceServer) ? (pid == StartupUtil::serviceProcessId())
                                                 : ProcessInfo(pid).isCurrentUser();
}

bool ControlWorker::checkServerTrusted()
{
    const bool isRejected = !isServerTrusted();

    // Once till the next successful connection, not by each reconnection
    if (isRejected && !isServerRejected()) {
        qCWarning(LC) << "Server is not trusted:" << id() << serverName();
    }

    m_isServerRejected = isRejected;

    return !isRejected;
}

bool ControlWorker::waitResultRead(const Control::Command &resultCommand, int msecs) const
{
    // Other messages from the server must not prolong the wait for the result
    const QDeadlineTimer deadline(resultWaitCount * msecs);

    int waitCount = resultWaitCount;

    // QLocalSocket::waitForBytesWritten() reads the pipe too: the result may be read already
    while (resultCommand == Control::CommandNone) {
        if (deadline.hasExpired())
            return false;

        const int waitMsecs = qMin(msecs, int(deadline.remainingTime()));

        if (!waitForRead(waitMsecs) && --waitCount <= 0)
            return false;
    }

    return true;
}

bool ControlWorker::waitForSent(int msecs) const
{
    return socket()->bytesToWrite() <= 0 || socket()->waitForBytesWritten(msecs);
}

bool ControlWorker::waitForRead(int msecs) const
{
    return socket()->waitForReadyRead(msecs);
}

void ControlWorker::processRequest()
{
    ++m_processing;

    while (hasRequestData()) {
        if (!readRequest()) {
            close();
            clearRequest();
            break;
        }
    }

    --m_processing;

    if (!isConnected()) {
        onDisconnected();
    }
}

bool ControlWorker::sendRequest(
        Control::Command command, quint32 requestId, const QVariantList &args)
{
    // DBG: qCDebug(LC) << "Send Command: id:" << id() << command << args.size();

    const QByteArray buffer = buildCommandData(command, requestId, args);
    if (buffer.isEmpty()) {
        qCWarning(LC) << "Bad RPC command to send:" << command << args;
        return false;
    }

    return sendCommandData(buffer);
}

void ControlWorker::clearRequest()
{
    m_requestHeader.clear();
    m_requestBuffer.clear();
}

bool ControlWorker::hasRequestData() const
{
    // The rest of the request's data may be smaller than a header
    const qint64 minSize =
            (m_requestHeader.command() == Control::CommandNone) ? sizeof(RequestHeader) : 1;

    return socket()->bytesAvailable() >= minSize;
}

bool ControlWorker::readRequest()
{
    if (m_requestHeader.command() == Control::CommandNone && !readRequestHeader())
        return false;

    const int bytesNeeded = m_requestHeader.dataSize() - m_requestBuffer.size();
    if (bytesNeeded > 0) {
        if (socket()->bytesAvailable() == 0)
            return true; // need more data

        const QByteArray data = socket()->read(bytesNeeded);
        if (data.isEmpty()) {
            qCWarning(LC) << "Bad request: empty";
            return false;
        }

        m_requestBuffer += data;

        if (data.size() < bytesNeeded)
            return true; // need more data
    }

    QVariantList args;
    if (!parseArgsData(m_requestBuffer, args, m_requestHeader.compressed()))
        return false;

    const Control::Command command = m_requestHeader.command();
    const quint32 requestId = m_requestHeader.requestId();

    clearRequest();

    dispatchRequest(command, requestId, args);

    return true;
}

void ControlWorker::dispatchRequest(
        Control::Command command, quint32 requestId, const QVariantList &args)
{
    // Their processing must not delay the result's reading
    if (m_isWaitingResult && !isResultCommand(command)) {
        m_deferredRequests.append({ .command = command, .requestId = requestId, .args = args });
        return;
    }

    // DBG: qCDebug(LC) << "requestReady>" << id() << command << args;

    emit requestReady(command, requestId, args);
}

bool ControlWorker::readRequestHeader()
{
    const int headerSize = socket()->read((char *) &m_requestHeader, sizeof(RequestHeader));
    if (headerSize != sizeof(RequestHeader)) {
        qCWarning(LC) << "Bad request header:" << "size=" << headerSize;
        return false;
    }

    if (m_requestHeader.command() == Control::CommandNone
            || m_requestHeader.dataSize() > dataMaxSize) {
        qCWarning(LC) << "Bad request:" << "command=" << m_requestHeader.command()
                      << "size=" << m_requestHeader.dataSize();
        return false;
    }

    return true;
}

QVariantList ControlWorker::buildArgs(const QStringList &list)
{
    QVariantList args;

    for (const auto &s : list) {
        if (s.size() > commandArgMaxSize)
            return {};

        args.append(s);
    }

    return args;
}
