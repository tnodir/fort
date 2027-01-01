#ifndef CONTROLWORKER_H
#define CONTROLWORKER_H

#include <QObject>
#include <QVariant>

#include "control.h"

QT_FORWARD_DECLARE_CLASS(QLocalSocket)
QT_FORWARD_DECLARE_CLASS(QTimer)

class ControlWorker : public QObject
{
    Q_OBJECT

public:
    enum ServerTrust : qint8 {
        TrustAnyServer = 0,
        TrustUserServer, // a process of the current user
        TrustServiceServer, // the running service
    };

    static constexpr int defaultWaitMsecs = 700;
    // Over the usual copying of a large DB
    static constexpr int backupWaitMsecs = 5 * 60 * 1000;
    // Over the usual clearing and shrinking of a large DB
    static constexpr int clearWaitMsecs = 20 * 1000;
    // The command's password dialog is closed after it
    static constexpr int passwordWaitMsecs = 2 * 60 * 1000;
    static constexpr int resultWaitCount = 3;
    static constexpr quint32 dataMaxSize = 1 * 1024 * 1024;

    explicit ControlWorker(QLocalSocket *socket, QObject *parent = nullptr);

    bool isServiceClient() const { return m_isServiceClient; }
    void setIsServiceClient(bool v) { m_isServiceClient = v; }

    bool isClientValidated() const { return m_isClientValidated; }
    void setIsClientValidated(bool v) { m_isClientValidated = v; }

    // Of the password sent by the client: not valid after the password's change
    QString passwordHash() const { return m_passwordHash; }
    void setPasswordHash(const QString &v) { m_passwordHash = v; }

    // Connect only to the trusted server's process
    ServerTrust serverTrust() const { return m_serverTrust; }
    void setServerTrust(ServerTrust v) { m_serverTrust = v; }

    // The last answered server isn't a trusted one
    bool isServerRejected() const { return m_isServerRejected; }

    bool isTryReconnect() const { return m_isTryReconnect; }
    void setIsTryReconnect(bool v) { m_isTryReconnect = v; }

    quint32 id() const { return m_id; }

    quint32 lastRequestId() const { return m_lastRequestId; }

    QString serverName() const { return m_serverName; }
    void setServerName(const QString &v);

    QLocalSocket *socket() const { return m_socket; }

    bool isConnected() const;
    // Unlike isConnected(), notices the disconnection not processed by the event loop yet
    bool checkConnected() const;
    QString errorString() const;

    // 0, if unknown
    quint32 serverProcessId() const;

    void setupForAsync();
    void closeForAsync();

    bool connectToServer();
    bool reconnectToServer();

    static QByteArray buildCommandData(
            Control::Command command, quint32 requestId = 0, const QVariantList &args = {});
    // Fails for a too large data: its receiver would close the connection
    bool sendCommandData(const QByteArray &commandData);

    bool sendCommand(Control::Command command, const QVariantList &args = {});
    bool postCommand(Control::Command command, const QVariantList &args = {});

    bool sendResult(quint32 requestId, bool ok, const QVariantList &args = {});
    // The client has to wait for the password dialog too
    bool sendPasswordWait(quint32 requestId);

    // Waits resultWaitCount times for the msecs at most.
    // Defers the other requests read meanwhile till processDeferredRequests().
    bool waitResult(const Control::Command &resultCommand, int msecs = defaultWaitMsecs);
    // Waits for passwordWaitMsecs more only after the sendPasswordWait() of the running instance
    bool waitCommandResult(Control::Command &resultCommand, int msecs = defaultWaitMsecs);
    void processDeferredRequests();

    bool waitForSent(int msecs = defaultWaitMsecs) const;
    bool waitForRead(int msecs = defaultWaitMsecs) const;

    // False for a too long argument
    static bool buildArgs(const QStringList &list, QVariantList &args);

signals:
    void connected();
    void disconnected();
    void requestReady(Control::Command command, quint32 requestId, const QVariantList &args);

public slots:
    void close();

private slots:
    void onConnected();
    void onDisconnected();

    void startReconnectTimer();
    void stopReconnectTimer();

    void processRequest();

private:
    bool isServerTrusted() const;
    bool checkServerTrusted();

    bool waitResultRead(const Control::Command &resultCommand, int msecs) const;

    bool sendRequest(Control::Command command, quint32 requestId, const QVariantList &args);

    void clearRequest();
    bool hasRequestData() const;
    bool readRequest();
    void dispatchRequest(Control::Command command, quint32 requestId, const QVariantList &args);

    bool readRequestHeader();

protected:
    struct RequestHeader
    {
        RequestHeader(Control::Command command = Control::CommandNone, bool compressed = false,
                quint32 dataSize = 0, quint32 requestId = 0) :
            m_command(command),
            m_compressed(compressed),
            m_dataSize(dataSize),
            m_requestId(requestId)
        {
        }

        Control::Command command() const { return static_cast<Control::Command>(m_command); }
        bool compressed() const { return m_compressed; }
        quint32 dataSize() const { return m_dataSize; }
        quint32 requestId() const { return m_requestId; }

        void clear()
        {
            m_command = Control::CommandNone;
            m_compressed = false;
            m_dataSize = 0;
            m_requestId = 0;
        }

    private:
        quint32 m_command : 8;
        quint32 m_compressed : 1;
        quint32 m_dataSize : 23;
        quint32 m_requestId; // the result has the request's id
    };

private:
    struct DeferredRequest
    {
        Control::Command command = Control::CommandNone;
        quint32 requestId = 0;
        QVariantList args;
    };

    bool m_isServiceClient : 1 = false;
    bool m_isClientValidated : 1 = false;
    bool m_isServerRejected : 1 = false;
    bool m_isTryReconnect : 1 = false;
    bool m_isReconnecting : 1 = false;
    bool m_isWaitingResult : 1 = false;

    ServerTrust m_serverTrust = TrustAnyServer;

    QAtomicInt m_processing = 0;

    const quint32 m_id = 0;
    quint32 m_lastRequestId = 0;

    RequestHeader m_requestHeader;
    QByteArray m_requestBuffer;

    QList<DeferredRequest> m_deferredRequests;

    QString m_passwordHash;
    QString m_serverName;
    QLocalSocket *m_socket = nullptr;
    QTimer *m_reconnectTimer = nullptr;
};

#endif // CONTROLWORKER_H
