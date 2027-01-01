#include "controlmanager.h"

#include <QApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLoggingCategory>
#include <QTimer>

#include <memory>

#include <fort_version.h>

#include <conf/inioptions.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>
#include <util/consoleinput.h>
#include <util/consoleoutput.h>
#include <util/osutil.h>
#include <util/variantutil.h>

#include "command/controlcommandmanager.h"
#include "command/controlcommandutil.h"
#include "controlworker.h"
#include "servicepipe.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("control");

inline constexpr int maxClientsCount = 9;

// The pipe's name may be taken by another process
inline constexpr int listenRetryMsecs = 1000;

// Over the tray process's wait for the service, which checks the password
inline constexpr int passwordResultWaitMsecs = 2 * ControlWorker::defaultWaitMsecs;

bool setUnknownCommandResult(ProcessCommandResult &r, const QString &controlCommand)
{
    // The option's value is the next argument, whatever it is
    const char *hint =
            controlCommand.startsWith('-') ? "Place the options after the command" : nullptr;

    return ControlCommandUtil::setErrorResult(
            r, Control::ErrorUnknownCommand, "Unknown control command: " + controlCommand, hint);
}

bool postCommandError(ProcessCommandResult *r, Control::ErrorCode errorCode,
        const char *errorMessage, const char *hint = nullptr)
{
    return r && ControlCommandUtil::setErrorResult(*r, errorCode, errorMessage, hint);
}

bool postConnectionError(ProcessCommandResult *r, const ControlWorker &w)
{
    return w.isServerRejected()
            ? postCommandError(r, Control::ErrorFailed, "Cannot verify the running instance")
            : postCommandError(r, Control::ErrorNotRunning,
                      "Cannot connect to the running instance",
                      "Ask the user to start Fort Firewall");
}

QString outputFilePath()
{
    const QString outputPath = settings()->outputPath();

    return outputPath.isEmpty() ? QString() : ControlCommandUtil::clientFilePath(outputPath);
}

// The command isn't run when its output would be lost
bool checkOutputFile(const ConsoleOutput &out, ProcessCommandResult &r)
{
    if (out.isFileFailed()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "Cannot open the output file: " + outputFilePath());
    }

    return true;
}

// The result's text is the error's output
bool setErrorOutput(ProcessCommandResult &r, bool ok)
{
    if (settings()->isJson()) {
        return ControlCommandUtil::setJsonErrorResult(r);
    }

    if (!r.hint.isEmpty()) {
        r.errorMessage += '\n' + r.hint;
    }

    return ok;
}

// The result's text is the command's output
void setOkOutput(ProcessCommandResult &r)
{
    if (settings()->isJson()) {
        ControlCommandUtil::setJsonOkResult(r);
        return;
    }

    for (const QString &warning : std::as_const(r.warnings)) {
        r.errorMessage += (r.errorMessage.isEmpty() ? "" : "\n") + ("Warning: " + warning);
    }
}

struct ClientCommand
{
    Control::Command command = Control::CommandNone;
    int resultWaitMsecs = ControlWorker::defaultWaitMsecs;
    QVariantList args;
};

// The worker's requestReady() sets the result's command
bool runClientCommand(ControlWorker &w, const ClientCommand &c, Control::Command &resultCommand,
        ProcessCommandResult *r)
{
    resultCommand = Control::CommandNone;

    // Send data
    if (!w.postCommand(c.command, c.args)) {
        return postCommandError(r, Control::ErrorFailed, "Cannot send the command");
    }

    // Read response
    if (!w.waitCommandResult(resultCommand, c.resultWaitMsecs)) {
        return postCommandError(r, Control::ErrorTimeout, "No result from the running instance");
    }

    return true;
}

}

ControlManager::ControlManager(QObject *parent) : QObject(parent) { }

ControlManager::~ControlManager()
{
    close();
}

void ControlManager::setUp()
{
    // Process control commands from clients
    listen();
}

ControlWorker *ControlManager::newServiceClient(QObject *parent) const
{
    auto socket = new QLocalSocket();
    auto w = new ControlWorker(socket, parent);
    socket->setParent(w);
    w->setupForAsync();
    w->setIsServiceClient(true);
    w->setServerTrust(ControlWorker::TrustServiceServer);

    connect(w, &ControlWorker::requestReady, this, &ControlManager::processRequest);

    w->setServerName(getServerName(/*isService=*/true));

    return w;
}

bool ControlManager::listen()
{
    if (m_server)
        return true;

    QString errorString;
    if (!openServer(errorString)) {
        startListenTimer(errorString);
        return false;
    }

    stopListenTimer();

    return true;
}

bool ControlManager::openServer(QString &errorString)
{
    const bool isService = settings()->isService();
    const QString serverName = getServerName(isService);

    ServicePipe servicePipe;
    if (isService && !servicePipe.create(serverName)) {
        errorString = servicePipe.errorString();
        return false;
    }

    auto server = std::make_unique<QLocalServer>();
    server->setMaxPendingConnections(maxClientsCount);

    if (!server->listen(serverName)) {
        errorString = server->errorString();
        return false;
    }

    m_server = server.release();
    m_server->setParent(this);

    connect(m_server, &QLocalServer::newConnection, this, &ControlManager::onNewConnection);

    return true;
}

void ControlManager::startListenTimer(const QString &errorString)
{
    if (m_listenTimer && m_listenTimer->isActive())
        return;

    // Once, not by each retry
    qCWarning(LC) << "Server listen error:" << errorString;

    if (!m_listenTimer) {
        m_listenTimer = new QTimer(this);
        m_listenTimer->setInterval(listenRetryMsecs);

        connect(m_listenTimer, &QTimer::timeout, this, &ControlManager::listen);
    }

    m_listenTimer->start();
}

void ControlManager::stopListenTimer()
{
    if (m_listenTimer) {
        m_listenTimer->stop();
    }
}

void ControlManager::close()
{
    stopListenTimer();

    if (m_server) {
        m_server->close();
        m_server = nullptr;
    }
}

void ControlManager::closeAllClients()
{
    // A closed client is removed from the list
    const auto clients = m_clients;

    for (ControlWorker *w : clients) {
        w->close();
    }
}

bool ControlManager::processCommandClient(ProcessCommandResult &r)
{
    ConsoleOutput out(outputFilePath());

    bool ok = checkOutputFile(out, r) && runCommandLine(r);

    if (ControlCommandUtil::isErrorResult(r, ok)) {
        ok = setErrorOutput(r, ok);
    } else {
        setOkOutput(r);
    }

    if (!r.errorMessage.isEmpty()) {
        out.write(QStringList { r.errorMessage });
    }

    return ok;
}

bool ControlManager::postCommand(Control::Command command, const QVariantList &args,
        ProcessCommandResult *r, int resultWaitMsecs)
{
    QLocalSocket socket;
    ControlWorker w(&socket);
    w.setupForAsync();

    Control::Command commandOk = Control::CommandNone;

    connect(&w, &ControlWorker::requestReady, this,
            [&commandOk, r](
                    Control::Command command, quint32 /*requestId*/, const QVariantList &args) {
                commandOk = command;

                if (r) {
                    ControlCommandUtil::resultFromVariants(*r, args);
                }
            });

    // Connect to UI process or Service
    if (!connectToAnyServer(w)) {
        return postConnectionError(r, w);
    }

    if (!postPassword(w, commandOk, r))
        return false;

    const ClientCommand clientCommand = {
        .command = command,
        .resultWaitMsecs = resultWaitMsecs,
        .args = args,
    };

    if (!runClientCommand(w, clientCommand, commandOk, r))
        return false;

    w.closeForAsync();

    return (commandOk == Control::Rpc_Result_Ok);
}

bool ControlManager::runCommandLine(ProcessCommandResult &r)
{
    const auto settings = Fort::settings();

    if (!settings->argumentsError().isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, settings->argumentsError());
    }

    const QString controlCommand = settings->controlCommand();

    const Control::Command command = Control::commandByName(controlCommand);

    if (command == Control::CommandNone) {
        return setUnknownCommandResult(r, controlCommand);
    }

    QVariantList args = ControlWorker::buildArgs(settings->args());
    if (args.isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Empty arguments for command: " + controlCommand);
    }

    OsUtil::allowOtherForegroundWindows(); // let the running instance to activate a window

    return readPassword(r) && ControlCommandManager::processCommandClient(command, args, r);
}

bool ControlManager::readPassword(ProcessCommandResult &r)
{
    if (!settings()->isPasswordStdin())
        return true;

    if (!ConsoleInput::readLine(m_password) || m_password.isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorPasswordRequired, "No password in the standard input");
    }

    return true;
}

bool ControlManager::postPassword(
        ControlWorker &w, Control::Command &resultCommand, ProcessCommandResult *r)
{
    if (m_password.isEmpty())
        return true;

    const ClientCommand clientCommand = {
        .command = Control::Rpc_ConfManager_checkPassword,
        .resultWaitMsecs = passwordResultWaitMsecs,
        .args = { m_password },
    };

    if (!runClientCommand(w, clientCommand, resultCommand, r))
        return false;

    if (resultCommand == Control::Rpc_Result_Ok)
        return true;

    // The running instance may have failed to check it
    if (r && !r->errorMessage.isEmpty())
        return false;

    return postCommandError(r, Control::ErrorPasswordRequired, "Wrong password");
}

bool ControlManager::connectToAnyServer(ControlWorker &w)
{
    // Connect to UI process server
    w.setServerTrust(ControlWorker::TrustUserServer);
    w.setServerName(getServerName(/*isService=*/false));
    if (w.connectToServer())
        return true;

    // Connect to Service server.
    // Not each user may query its process: checked only before sending the password.
    w.setServerTrust(m_password.isEmpty() ? ControlWorker::TrustAnyServer
                                          : ControlWorker::TrustServiceServer);
    w.setServerName(getServerName(/*isService=*/true));
    if (w.connectToServer())
        return true;

    return false;
}

void ControlManager::onNewConnection()
{
    const bool hasPassword = settings()->hasPassword();

    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        if (m_clients.size() > maxClientsCount) {
            qCWarning(LC) << "Client dropped: Count limit";
            delete socket;
            continue;
        }

        auto w = new ControlWorker(socket, this);
        socket->setParent(w);
        w->setupForAsync();

        w->setIsClientValidated(!hasPassword);

        connect(w, &ControlWorker::disconnected, this, &ControlManager::onDisconnected);
        connect(w, &ControlWorker::requestReady, this, &ControlManager::processRequest);

        m_clients.append(w);

        qCDebug(LC) << "Client connected: id:" << w->id() << "count:" << m_clients.size();
    }
}

void ControlManager::onDisconnected()
{
    ControlWorker *w = qobject_cast<ControlWorker *>(sender());
    if (Q_UNLIKELY(!w))
        return;

    qCDebug(LC) << "Client disconnected: id:" << w->id();

    w->deleteLater();
    m_clients.removeOne(w);
}

bool ControlManager::processRequest(
        Control::Command command, quint32 requestId, const QVariantList &args)
{
    ControlWorker *w = qobject_cast<ControlWorker *>(sender());
    if (Q_UNLIKELY(!w))
        return false;

    // DBG: qCDebug(LC) << "Client requested: id:" << w->id() << command << args.size();

    // XXX: OsUtil::setThreadIsBusy(true);

    ProcessCommandResult r;
    r.cmdLineMode = Control::CmdLineMode(ini().cmdLineMode());

    const bool ok = ControlCommandManager::processCommand(
            {
                    .worker = w,
                    .command = command,
                    .requestId = requestId,
                    .args = args,
            },
            r);

    if (!ok) {
        qCDebug(LC) << "Bad command:" << command << args << "Error:" << r.errorMessage;
    }

    // XXX: OsUtil::setThreadIsBusy(false);

    return ok;
}

QString ControlManager::getServerName(bool isService)
{
    return QLatin1String(APP_BASE) + (isService ? "Svc" : OsUtil::userName()) + "Pipe";
}
