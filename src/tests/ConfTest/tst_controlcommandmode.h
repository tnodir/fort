#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QRandomGenerator>

#include <memory>

#include <fort_version.h>

#include <conf/inioptions.h>
#include <control/command/controlcommandgraph.h>
#include <control/command/controlcommandmain.h>
#include <control/command/controlcommandmanager.h>
#include <control/command/controlcommandwindow.h>
#include <control/control.h>
#include <control/controlworker.h>
#include <manager/envmanager.h>
#include <rpc/rpcmanager.h>
#include <rpc/windowmanagerfake.h>
#include <stat/conntrafmanager.h>
#include <stat/pendingconnmanager.h>
#include <stat/statconnmanager.h>

#include "tst_controlcommandlist.h"

class ControlCommandModeTest : public ControlCommandListTest
{
protected:
    static constexpr quint32 testRequestId = 7;

    struct Command
    {
        Control::Command command;
        QVariantList args;

        std::string toString() const;
    };

    void SetUp() override;

    static QVector<Command> readingCommands();
    static QVector<Command> changingCommands();

    // By the commands' manager, as of a client
    static ProcessCommandResult process(const Command &command, Control::CmdLineMode cmdLineMode);
    static ProcessCommandResult process(
            const Command &command, Control::CmdLineMode cmdLineMode, ControlWorker &w);

    // The command is not rejected by the mode or the password
    static bool isAllowed(const ProcessCommandResult &r);

    bool writeIni(const QByteArray &protectText);

protected:
    EnvManager m_envManager;
    RpcManager m_rpcManager;
    StatManager m_statManager { ":memory:" };
    StatConnManager m_statConnManager { ":memory:" };
    PendingConnManager m_pendingConnManager { ":memory:" };
    ConnTrafManager m_connTrafManager { ":memory:" };
};

// With a connected client, waiting for the result
class ControlCommandClientTest : public ControlCommandModeTest
{
protected:
    void SetUp() override;

    // Its disconnection is noticed as by the password dialog's event loop
    void disconnectClient();

    // Wait till the client reads so many results in all
    bool receiveResults(int count);

    // The confirmation's text without the direction marks
    QString confirmedText(int index) const;

    static Command addGroupCommand() { return { Control::CommandGroup, { "add", "Group" } }; }

    ProcessCommandResult addGroup(Control::CmdLineMode cmdLineMode);
    ProcessCommandResult sendPassword(const QString &password);
    int groupsCount() const;

protected:
    QLocalServer m_server;
    QLocalSocket m_client;
    ControlWorker m_clientWorker { &m_client };
    std::unique_ptr<ControlWorker> m_worker;

    // Received by the client
    QList<Control::Command> m_results;
};

std::string ControlCommandModeTest::Command::toString() const
{
    QString text;
    QDebug(&text) << command << args;

    return text.toStdString();
}

void ControlCommandModeTest::SetUp()
{
    ControlCommandListTest::SetUp();

    m_ioc.set<EnvManager>(m_envManager);
    m_ioc.set<RpcManager>(m_rpcManager);
    m_ioc.set<StatManager>(m_statManager);
    m_ioc.set<StatConnManager>(m_statConnManager);
    m_ioc.set<PendingConnManager>(m_pendingConnManager);
    m_ioc.set<ConnTrafManager>(m_connTrafManager);

    m_statManager.setUp();
    m_statConnManager.setUp();
    m_pendingConnManager.setUp();
}

QVector<ControlCommandModeTest::Command> ControlCommandModeTest::readingCommands()
{
    return {
        { Control::CommandFilter, { "report" } },
        { Control::CommandFilterMode, { "report" } },
        { Control::CommandBlock, { "report" } },
        { Control::CommandProg, { "get", "a.exe" } },
        { Control::CommandProg, { "get-filters", "a.exe", "a.txt" } },
        { Control::CommandProg, { "get-rules", "a.exe", "a.txt" } },
        { Control::CommandProg, { "list" } },
        { Control::CommandProg, { "report", "a.exe" } },
        { Control::CommandRule, { "get", "Rule" } },
        { Control::CommandRule, { "get-text", "Rule", "a.txt" } },
        { Control::CommandRule, { "list" } },
        { Control::CommandRule, { "report", "Rule" } },
        { Control::CommandGroup, { "list" } },
        { Control::CommandGroup, { "report", "1" } },
        { Control::CommandZone, { "get", "1" } },
        { Control::CommandZone, { "get-text", "1", "a.txt" } },
        { Control::CommandZone, { "list" } },
        { Control::CommandAddr, { "get-text", "local-net", "a.txt" } },
        { Control::CommandAddr, { "get-zones", "local-net" } },
        { Control::CommandProxy, { "get", "1" } },
        { Control::CommandProxy, { "list" } },
        { Control::CommandProxy, { "report" } },
        { Control::CommandScenario, { "list" } },
        { Control::CommandScenario, { "report" } },
        { Control::CommandConf, { "get" } },
        { Control::CommandConn, { "list" } },
        { Control::CommandTraffic, { "get", "a.exe" } },
        { Control::CommandPending, { "list" } },
        { Control::CommandDns, { "report" } },
    };
}

QVector<ControlCommandModeTest::Command> ControlCommandModeTest::changingCommands()
{
    return {
        { Control::CommandFilter, { "on" } },
        { Control::CommandFilter, { "off" } },
        { Control::CommandFilterMode, { "learn" } },
        { Control::CommandFilterMode, { "ask" } },
        { Control::CommandFilterMode, { "block" } },
        { Control::CommandFilterMode, { "allow" } },
        { Control::CommandFilterMode, { "ignore" } },
        { Control::CommandBlock, { "no" } },
        { Control::CommandBlock, { "inet" } },
        { Control::CommandBlock, { "lan" } },
        { Control::CommandBlock, { "inet-lan" } },
        { Control::CommandBlock, { "all" } },
        { Control::CommandProg, { "allow", "a.exe" } },
        { Control::CommandProg, { "block", "a.exe" } },
        { Control::CommandProg, { "kill", "a.exe" } },
        { Control::CommandProg, { "ask", "a.exe" } },
        { Control::CommandProg, { "add", "a.exe" } },
        { Control::CommandProg, { "del", "a.exe" } },
        { Control::CommandProg, { "set", "a.exe", "parked=1" } },
        { Control::CommandProg, { "set-filters", "a.exe", "tcp(80)" } },
        { Control::CommandProg, { "set-rules", "a.exe", "Rule" } },
        { Control::CommandProg, { "add-rule", "a.exe", "Rule" } },
        { Control::CommandRule, { "on", "Rule" } },
        { Control::CommandRule, { "off", "Rule" } },
        { Control::CommandRule, { "del", "Rule" } },
        { Control::CommandRule, { "add", "Rule", "tcp(80)" } },
        { Control::CommandRule, { "set", "Rule", "enabled=1" } },
        { Control::CommandRule, { "set-text", "Rule", "tcp(80)" } },
        { Control::CommandGroup, { "on", "1" } },
        { Control::CommandGroup, { "off", "1" } },
        { Control::CommandGroup, { "add", "Group" } },
        { Control::CommandGroup, { "del", "1" } },
        { Control::CommandGroup, { "set", "1", "enabled=1" } },
        { Control::CommandZone, { "update" } },
        { Control::CommandZone, { "add", "Zone", "1.1.1.1" } },
        { Control::CommandZone, { "del", "1" } },
        { Control::CommandAddr, { "set-text", "local-net", "1.1.1.1" } },
        { Control::CommandAddr, { "set-zones", "local-net", "1" } },
        { Control::CommandPeriod, { "add", "Period", "1-5" } },
        { Control::CommandPeriod, { "del", "1" } },
        { Control::CommandProxy, { "add", "Proxy", "127.0.0.1", "1080" } },
        { Control::CommandProxy, { "del", "1" } },
        { Control::CommandProxy, { "default", "off" } },
        { Control::CommandScenario, { "switch", "1" } },
        { Control::CommandScenario, { "add", "Scenario" } },
        { Control::CommandScenario, { "set", "1", "name=Home" } },
        { Control::CommandScenario, { "del", "2" } },
        { Control::CommandConf, { "set", "filterEnabled=0" } },
        { Control::CommandConf, { "update-driver" } },
        { Control::CommandPending, { "allow", "1" } },
        { Control::CommandPending, { "block", "1" } },
        { Control::CommandPending, { "continue", "1" } },
        { Control::CommandPending, { "allow-proc", "1" } },
        { Control::CommandHistory, { "clear", "all" } },
        { Control::CommandHistory, { "clear", "a.exe" } },
        { Control::CommandBackup, { "export", "C:/backup" } },
        { Control::CommandBackup, { "import", "C:/backup" } },
        { Control::CommandDns, { "test" } },
        { Control::CommandSimulate, { "a.exe", "1.1.1.1" } },
        { Control::CommandWindow, { "show", "options" } },
        { Control::CommandUi, { "tree" } },
        { Control::CommandReport, { "report.zip" } },
    };
}

ProcessCommandResult ControlCommandModeTest::process(
        const Command &command, Control::CmdLineMode cmdLineMode)
{
    // Not connected: only the result is checked
    QLocalSocket socket;
    ControlWorker w(&socket);

    return process(command, cmdLineMode, w);
}

ProcessCommandResult ControlCommandModeTest::process(
        const Command &command, Control::CmdLineMode cmdLineMode, ControlWorker &w)
{
    ProcessCommandResult r;
    r.cmdLineMode = cmdLineMode;

    ControlCommandManager::processCommand(
            {
                    .worker = &w,
                    .command = command.command,
                    .requestId = testRequestId,
                    .args = command.args,
            },
            r);

    return r;
}

bool ControlCommandModeTest::isAllowed(const ProcessCommandResult &r)
{
    static const QStringList rejections = { "Command line disabled", "Command line is read-only",
        "Password required", "Set the password first", "Command not confirmed" };

    // The usage is of the invalid arguments
    return !rejections.contains(r.errorMessage) && !r.errorMessage.startsWith("Usage:");
}

bool ControlCommandModeTest::writeIni(const QByteArray &protectText)
{
    const QByteArray data =
            "[base]\nversion=" + QByteArray::number(APP_VERSION) + "\n[protect]\n" + protectText;

    if (!FileUtil::writeFileData(m_settings.filePath(), data))
        return false;

    m_settings.reload();

    return true;
}

void ControlCommandClientTest::SetUp()
{
    ControlCommandModeTest::SetUp();

    ASSERT_TRUE(m_server.listen(
            QString("fort-test-%1").arg(QRandomGenerator::global()->generate64(), 0, 16)));

    m_clientWorker.setupForAsync();

    QObject::connect(&m_clientWorker, &ControlWorker::requestReady, &m_clientWorker,
            [&](Control::Command command, quint32 requestId, const QVariantList & /*args*/) {
                EXPECT_EQ(requestId, testRequestId);
                m_results.append(command);
            });

    m_client.connectToServer(m_server.fullServerName());
    ASSERT_TRUE(m_client.waitForConnected(5000));
    ASSERT_TRUE(m_server.hasPendingConnections() || m_server.waitForNewConnection(5000));

    m_worker = std::make_unique<ControlWorker>(m_server.nextPendingConnection());

    m_settings.setPassword("password");
}

void ControlCommandClientTest::disconnectClient()
{
    m_client.abort();

    m_worker->waitForRead(5000);
    ASSERT_FALSE(m_worker->isConnected());
}

bool ControlCommandClientTest::receiveResults(int count)
{
    while (m_results.size() < count) {
        if (!m_clientWorker.waitForRead(5000))
            return false;
    }

    return m_results.size() == count;
}

QString ControlCommandClientTest::confirmedText(int index) const
{
    return m_windowManager.confirmedTexts.value(index).remove(QChar(0x200E));
}

ProcessCommandResult ControlCommandClientTest::addGroup(Control::CmdLineMode cmdLineMode)
{
    return process(addGroupCommand(), cmdLineMode, *m_worker);
}

ProcessCommandResult ControlCommandClientTest::sendPassword(const QString &password)
{
    return process({ Control::Rpc_ConfManager_checkPassword, { password } }, Control::CmdLineFull,
            *m_worker);
}

int ControlCommandClientTest::groupsCount() const
{
    return int(list(ControlCommandGroup()).size());
}

TEST_F(ControlCommandModeTest, readingCommands)
{
    for (const Command &command : readingCommands()) {
        const ProcessCommandResult fullResult = process(command, Control::CmdLineFull);
        ASSERT_TRUE(isAllowed(fullResult)) << command.toString();

        for (const auto cmdLineMode : { Control::CmdLineConfirmed, Control::CmdLineReadOnly }) {
            const ProcessCommandResult r = process(command, cmdLineMode);
            ASSERT_EQ(r.ok, fullResult.ok) << command.toString();
            ASSERT_EQ(r.commandResult, fullResult.commandResult) << command.toString();
            ASSERT_EQ(r.errorMessage, fullResult.errorMessage) << command.toString();
        }

        ASSERT_EQ(process(command, Control::CmdLineDisabled).errorMessage, "Command line disabled")
                << command.toString();
    }

    m_settings.setPassword("password");

    for (const Command &command : readingCommands()) {
        ASSERT_EQ(process(command, Control::CmdLineFull).errorMessage, "Password required")
                << command.toString();
        ASSERT_TRUE(isAllowed(process(command, Control::CmdLineConfirmed))) << command.toString();
        ASSERT_TRUE(isAllowed(process(command, Control::CmdLineReadOnly))) << command.toString();
        ASSERT_EQ(process(command, Control::CmdLineDisabled).errorMessage, "Command line disabled")
                << command.toString();
    }

    ASSERT_TRUE(m_windowManager.confirmedTexts.isEmpty());
}

TEST_F(ControlCommandModeTest, changingCommands)
{
    const auto checkRejected = [](Control::CmdLineMode cmdLineMode, const char *errorMessage) {
        for (const Command &command : changingCommands()) {
            const ProcessCommandResult r = process(command, cmdLineMode);
            ASSERT_FALSE(r.ok) << command.toString();
            ASSERT_EQ(r.errorMessage, errorMessage) << command.toString();
        }
    };

    checkRejected(Control::CmdLineConfirmed, "Set the password first");
    checkRejected(Control::CmdLineReadOnly, "Command line is read-only");
    checkRejected(Control::CmdLineDisabled, "Command line disabled");

    m_settings.setPassword("password");

    checkRejected(Control::CmdLineFull, "Password required");
    checkRejected(Control::CmdLineConfirmed, "Command not confirmed");
    checkRejected(Control::CmdLineReadOnly, "Command line is read-only");
    checkRejected(Control::CmdLineDisabled, "Command line disabled");

    // The entered password doesn't allow them
    m_settings.setPasswordChecked(true);

    checkRejected(Control::CmdLineConfirmed, "Command not confirmed");
    checkRejected(Control::CmdLineReadOnly, "Command line is read-only");
}

TEST_F(ControlCommandModeTest, errorCodes)
{
    const Command reading = { Control::CommandFilter, { "report" } };
    const Command changing = { Control::CommandFilter, { "on" } };

    ASSERT_EQ(process(reading, Control::CmdLineFull).errorCode, Control::ErrorNone);
    ASSERT_EQ(process(reading, Control::CmdLineDisabled).errorCode, Control::ErrorDisabled);
    ASSERT_EQ(process(changing, Control::CmdLineReadOnly).errorCode, Control::ErrorReadOnly);
    ASSERT_EQ(
            process(changing, Control::CmdLineConfirmed).errorCode, Control::ErrorPasswordRequired);

    m_settings.setPassword("password");

    ASSERT_EQ(process(changing, Control::CmdLineFull).errorCode, Control::ErrorPasswordRequired);
    ASSERT_EQ(process(changing, Control::CmdLineConfirmed).errorCode, Control::ErrorNotConfirmed);

    m_settings.setPasswordChecked(true);

    const auto errorCode = [](Control::Command command, const QVariantList &args) {
        return process({ command, args }, Control::CmdLineFull).errorCode;
    };

    ASSERT_EQ(errorCode(Control::CommandFilter, { "unknown" }), Control::ErrorInvalidArgument);
    ASSERT_EQ(errorCode(Control::CommandRule, { "get", "" }), Control::ErrorInvalidArgument);
    ASSERT_EQ(errorCode(Control::CommandProg, { "get", "a.exe" }), Control::ErrorNotFound);
    ASSERT_EQ(errorCode(Control::CommandGroup, { "on", "30" }), Control::ErrorNotFound);
    ASSERT_EQ(errorCode(Control::CommandRule, { "on", "Rule" }), Control::ErrorNotFound);
    ASSERT_EQ(errorCode(Control::CommandRule, { "add", "Rule", "tcp(80)" }), Control::ErrorNone);
    ASSERT_EQ(errorCode(Control::CommandRule, { "add", "Rule", "tcp(80)" }),
            Control::ErrorAlreadyExists);

    Rule rule;
    rule.ruleName = "Rule";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));
    ASSERT_EQ(errorCode(Control::CommandRule, { "on", "Rule" }), Control::ErrorAmbiguous);
}

TEST_F(ControlCommandModeTest, notFoundFails)
{
    const Command commands[] = {
        { Control::CommandProg, { "get", "a.exe" } },
        { Control::CommandTraffic, { "get", "a.exe" } },
        { Control::CommandPending, { "allow", "1" } },
        { Control::CommandPending, { "allow-proc", "1" } },
        { Control::CommandPeriod, { "del", "1" } },
        { Control::CommandProxy, { "del", "1" } },
        { Control::CommandProxy, { "default", "1" } },
        { Control::CommandZone, { "get-text", "1", "zone.txt" } },
    };

    for (const Command &command : commands) {
        ProcessCommandResult r = process(command, Control::CmdLineFull);

        ASSERT_FALSE(r.ok) << command.toString();
        ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << command.toString();

        // The client's exit code is 99
        ASSERT_TRUE(ControlCommandUtil::setTextErrorResult(r, r.ok)) << command.toString();
        ASSERT_EQ(int(r.commandResult), 99) << command.toString();
    }
}

TEST_F(ControlCommandModeTest, alwaysAllowed)
{
    ASSERT_TRUE(ControlCommandMain().isAlwaysAllowed({ "show" }));
    ASSERT_TRUE(ControlCommandGraph().isAlwaysAllowed({ "show" }));
    ASSERT_TRUE(ControlCommandWindow().isAlwaysAllowed({ "show", "main" }));

    ASSERT_FALSE(ControlCommandWindow().isAlwaysAllowed({ "show", "options" }));
    ASSERT_FALSE(ControlCommandWindow().isAlwaysAllowed({ "show", "unknown" }));
    ASSERT_FALSE(ControlCommandProg().isAlwaysAllowed({ "list" }));
}

TEST_F(ControlCommandModeTest, unknownMode)
{
    IniOptions ini(&m_settings);

    for (const char *modeText : { "4", "-1", "100", "full", "" }) {
        ASSERT_TRUE(writeIni(QByteArray("cmdLineMode=") + modeText + '\n'));
        ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineDisabled) << modeText;
    }

    const auto unknownMode = Control::CmdLineMode(Control::CmdLineModeCount);

    for (const Command &command : readingCommands() + changingCommands()) {
        ASSERT_EQ(process(command, unknownMode).errorMessage, "Command line disabled")
                << command.toString();
    }
}

TEST_F(ControlCommandModeTest, readingRpcs)
{
    // The tray process isn't validated by the service, when no password is asked
    ASSERT_FALSE(Control::commandRequiresValidation(Control::Rpc_StatManager_flushMasterTraffic));

    // Rewrites the whole driver conf and reauthorizes the connections
    ASSERT_TRUE(Control::commandRequiresValidation(Control::Rpc_ConfAppManager_updateDriverConf));

    // Builds the conf anew and reads all the zones from the disk
    ASSERT_TRUE(Control::commandRequiresValidation(Control::Rpc_ConfManager_simulateConn));
}

TEST_F(ControlCommandModeTest, reportRpcs)
{
    ASSERT_TRUE(Control::commandRequiresValidation(Control::Rpc_ReportManager_createReport));

    // Comes by the control client's new connection, not validated by the password
    ASSERT_FALSE(Control::commandRequiresValidation(Control::Rpc_ReportManager_removeReport));
}

TEST_F(ControlCommandModeTest, iniMode)
{
    IniOptions ini(&m_settings);

    ASSERT_TRUE(writeIni({}));
    ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineFull);

    // The older version's key
    ASSERT_TRUE(writeIni("disableCmdLine=false\n"));
    ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineFull);

    ASSERT_TRUE(writeIni("disableCmdLine=true\n"));
    ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineDisabled);

    m_settings.clearCache();
    ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineDisabled);

    // The mode's key is preferred
    ASSERT_TRUE(writeIni("cmdLineMode=0\ndisableCmdLine=true\n"));
    ASSERT_EQ(ini.cmdLineMode(), Control::CmdLineFull);

    for (const auto cmdLineMode : { Control::CmdLineReadOnly, Control::CmdLineConfirmed,
                 Control::CmdLineFull, Control::CmdLineDisabled }) {
        ini.setCmdLineMode(cmdLineMode);
        ASSERT_EQ(ini.cmdLineMode(), cmdLineMode);

        ini.saveAndClear();
        m_settings.reload();
        ASSERT_EQ(ini.cmdLineMode(), cmdLineMode);
    }
}

TEST_F(ControlCommandClientTest, fullPassword)
{
    m_windowManager.onCheckPassword = [] { return false; };
    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Password required");

    bool temporaryChecked = true;
    m_windowManager.onCheckPassword = [&] {
        temporaryChecked = m_settings.passwordTemporaryChecked();
        return true;
    };
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);

    ASSERT_FALSE(temporaryChecked);
    ASSERT_FALSE(m_settings.passwordTemporaryChecked());
    ASSERT_EQ(m_windowManager.closedDialogs, 0);
}

TEST_F(ControlCommandClientTest, fullPasswordWait)
{
    // The client is told to wait before the dialog
    bool isWaitReceived = false;
    m_windowManager.onCheckPassword = [&] {
        isWaitReceived = receiveResults(1);
        return true;
    };
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);

    ASSERT_TRUE(isWaitReceived);
    ASSERT_TRUE(receiveResults(2));
    ASSERT_EQ(m_results,
            QList<Control::Command>({ Control::Rpc_Result_PasswordWait, Control::Rpc_Result_Ok }));
}

TEST_F(ControlCommandClientTest, fullUnlocked)
{
    m_settings.setPasswordChecked(true, FortSettings::UnlockApp);
    m_windowManager.onCheckPassword = [] { return false; };

    // No dialog to wait for
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);
    ASSERT_TRUE(receiveResults(1));
    ASSERT_EQ(m_results, QList<Control::Command>({ Control::Rpc_Result_Ok }));
}

TEST_F(ControlCommandClientTest, noPasswordWait)
{
    const Command listCommand = { Control::CommandGroup, { "list" } };

    ASSERT_TRUE(process(listCommand, Control::CmdLineReadOnly, *m_worker).ok);
    ASSERT_FALSE(addGroup(Control::CmdLineReadOnly).ok);

    m_settings.setPassword({});
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);

    ASSERT_TRUE(receiveResults(3));
    ASSERT_EQ(m_results,
            QList<Control::Command>(
                    { Control::Rpc_Result_Ok, Control::Rpc_Result_Error, Control::Rpc_Result_Ok }));
}

TEST_F(ControlCommandClientTest, sentPassword)
{
    bool isAsked = false;
    m_windowManager.onCheckPassword = [&] {
        isAsked = true;
        return false;
    };

    ASSERT_FALSE(sendPassword("wrong").ok);
    ASSERT_FALSE(m_worker->isClientValidated());
    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Password required");
    ASSERT_TRUE(isAsked);

    isAsked = false;
    ASSERT_TRUE(sendPassword("password").ok);
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);
    ASSERT_FALSE(isAsked);

    // Of the client's command only
    ASSERT_FALSE(m_settings.passwordTemporaryChecked());
    ASSERT_FALSE(m_settings.passwordChecked());
    ASSERT_FALSE(process(addGroupCommand(), Control::CmdLineFull).ok);

    ASSERT_TRUE(receiveResults(5));
    ASSERT_EQ(m_results,
            QList<Control::Command>({ Control::Rpc_Result_Error, Control::Rpc_Result_PasswordWait,
                    Control::Rpc_Result_Error, Control::Rpc_Result_Ok, Control::Rpc_Result_Ok }));
}

TEST_F(ControlCommandClientTest, sentPasswordNotSet)
{
    m_settings.setPassword({});

    ASSERT_TRUE(sendPassword("password").ok);
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);
}

TEST_F(ControlCommandClientTest, sentPasswordChanged)
{
    ASSERT_TRUE(sendPassword("password").ok);
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);

    m_settings.setPassword("password2");
    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Password required");

    ASSERT_TRUE(sendPassword("password2").ok);
    ASSERT_TRUE(addGroup(Control::CmdLineFull).ok);
}

TEST_F(ControlCommandClientTest, passwordSetAfterConnection)
{
    // As of a client connected without a password
    m_worker->setIsClientValidated(true);
    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Password required");

    m_settings.setPassword({});
    ASSERT_TRUE(sendPassword({}).ok);

    m_settings.setPassword("password");
    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Password required");
}

TEST_F(ControlCommandClientTest, sentPasswordOtherModes)
{
    ASSERT_TRUE(sendPassword("password").ok);

    // Doesn't confirm the command
    ASSERT_EQ(addGroup(Control::CmdLineConfirmed).errorMessage, "Command not confirmed");
    ASSERT_EQ(addGroup(Control::CmdLineReadOnly).errorMessage, "Command line is read-only");
    ASSERT_EQ(addGroup(Control::CmdLineDisabled).errorMessage, "Command line disabled");
}

TEST_F(ControlCommandClientTest, fullOtherDialog)
{
    m_windowManager.passwordDialogOpen = true;
    m_windowManager.onCheckPassword = [] { return false; };

    ASSERT_EQ(addGroup(Control::CmdLineFull).errorMessage, "Another password dialog is open");
}

TEST_F(ControlCommandClientTest, fullDisconnectedByDialog)
{
    // The right password is entered, but the client gave up
    m_windowManager.onCheckPassword = [&] {
        disconnectClient();
        return true;
    };

    const ProcessCommandResult r = addGroup(Control::CmdLineFull);
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "Password required");
    ASSERT_EQ(m_windowManager.closedDialogs, 1);

    m_windowManager.onCheckPassword = {};
    m_settings.setPassword({});
    ASSERT_EQ(groupsCount(), 0);
}

TEST_F(ControlCommandClientTest, fullDisconnectedBeforeDialog)
{
    bool isAsked = false;
    m_windowManager.onCheckPassword = [&] {
        isAsked = true;
        return true;
    };

    m_client.abort();
    m_worker->waitForRead(5000);

    ASSERT_FALSE(addGroup(Control::CmdLineFull).ok);
    ASSERT_FALSE(isAsked);
}

TEST_F(ControlCommandClientTest, confirmed)
{
    bool temporaryChecked = true;
    m_windowManager.onConfirmCommand = [&] {
        temporaryChecked = m_settings.passwordTemporaryChecked();
        return true;
    };

    ASSERT_TRUE(addGroup(Control::CmdLineConfirmed).ok);
    ASSERT_EQ(m_windowManager.confirmedTexts.size(), 1);
    ASSERT_EQ(confirmedText(0), "group add Group");

    // Of the one command only
    ASSERT_FALSE(temporaryChecked);
    ASSERT_FALSE(m_settings.passwordTemporaryChecked());
    ASSERT_FALSE(m_settings.passwordChecked());

    m_windowManager.onConfirmCommand = {};

    const Command delCommand = { Control::CommandGroup, { "del", "1" } };
    ASSERT_EQ(process(delCommand, Control::CmdLineConfirmed, *m_worker).errorMessage,
            "Command not confirmed");
    ASSERT_EQ(confirmedText(1), "group del 1");

    m_settings.setPassword({});
    ASSERT_EQ(groupsCount(), 1);
}

TEST_F(ControlCommandClientTest, confirmedPasswordWait)
{
    const Command listCommand = { Control::CommandGroup, { "list" } };
    ASSERT_TRUE(process(listCommand, Control::CmdLineConfirmed, *m_worker).ok);

    bool isWaitReceived = false;
    m_windowManager.onConfirmCommand = [&] {
        isWaitReceived = receiveResults(2);
        return true;
    };
    ASSERT_TRUE(addGroup(Control::CmdLineConfirmed).ok);

    ASSERT_TRUE(isWaitReceived);
    ASSERT_TRUE(receiveResults(3));
    ASSERT_EQ(m_results,
            QList<Control::Command>({ Control::Rpc_Result_Ok, Control::Rpc_Result_PasswordWait,
                    Control::Rpc_Result_Ok }));
}

TEST_F(ControlCommandClientTest, confirmedUnlocked)
{
    // The unlocked windows and password don't confirm the command
    m_settings.setPasswordChecked(true, FortSettings::UnlockApp);
    m_windowManager.onCheckPassword = [] { return true; };

    ASSERT_EQ(addGroup(Control::CmdLineConfirmed).errorMessage, "Command not confirmed");
    ASSERT_EQ(m_windowManager.confirmedTexts.size(), 1);
    ASSERT_TRUE(m_settings.passwordChecked());
}

TEST_F(ControlCommandClientTest, confirmedUsage)
{
    m_windowManager.onConfirmCommand = [] { return true; };

    const Command command = { Control::CommandGroup, { "add" } };
    const ProcessCommandResult r = process(command, Control::CmdLineConfirmed, *m_worker);

    ASSERT_TRUE(r.errorMessage.startsWith("Usage:"));
    ASSERT_TRUE(m_windowManager.confirmedTexts.isEmpty());
}

TEST_F(ControlCommandClientTest, confirmedOtherDialog)
{
    // Over the password dialog
    m_windowManager.passwordDialogOpen = true;
    m_windowManager.onConfirmCommand = [] { return true; };
    ASSERT_TRUE(addGroup(Control::CmdLineConfirmed).ok);

    m_windowManager.commandDialogOpen = true;
    m_windowManager.onConfirmCommand = {};
    ASSERT_EQ(addGroup(Control::CmdLineConfirmed).errorMessage, "Another password dialog is open");
}

TEST_F(ControlCommandClientTest, confirmedDisconnected)
{
    m_windowManager.onConfirmCommand = [&] {
        disconnectClient();
        return true;
    };

    ASSERT_FALSE(addGroup(Control::CmdLineConfirmed).ok);
    ASSERT_EQ(m_windowManager.closedCommandDialogs, 1);
    ASSERT_EQ(m_windowManager.closedDialogs, 0);

    m_settings.setPassword({});
    ASSERT_EQ(groupsCount(), 0);
}

TEST_F(ControlCommandClientTest, confirmedTooLarge)
{
    m_windowManager.onConfirmCommand = [] { return true; };

    const Command command = { Control::CommandGroup,
        { "add", QString(ControlWorker::dataMaxSize, 'a') } };

    ASSERT_EQ(process(command, Control::CmdLineConfirmed, *m_worker).errorMessage,
            "Too large command to confirm");
    ASSERT_TRUE(m_windowManager.confirmedTexts.isEmpty());
}

TEST_F(ControlCommandClientTest, confirmedByService)
{
    // The service without the tray process
    WindowManagerFake windowManager;
    m_ioc.set<WindowManager>(windowManager);

    ASSERT_EQ(addGroup(Control::CmdLineConfirmed).errorMessage, "Command not confirmed");
}
