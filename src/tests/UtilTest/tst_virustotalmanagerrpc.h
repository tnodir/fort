#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/confmanager.h>
#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <driver/drivermanager.h>
#include <rpc/appinfomanagerrpc.h>
#include <rpc/rpcmanager.h>
#include <rpc/virustotalmanagerrpc.h>
#include <util/ioc/ioccontainer.h>

namespace {

class RpcClientSettings : public IniFileSettings
{
public:
    explicit RpcClientSettings(const QString &filePath) : IniFileSettings(filePath)
    {
        setHasService(true);
    }
};

// Doesn't use the pipes of the installed Fort
class RpcControlManager : public ControlManager
{
public:
    explicit RpcControlManager(const QString &serverName) : m_serverName(serverName) { }

    void setUp() override { }

    ControlWorker *newServiceClient(QObject *parent) const override
    {
        ControlWorker *w = ControlManager::newServiceClient(parent);
        w->setServerName(m_serverName);
        w->setServerTrust(ControlWorker::TrustAnyServer); // the test's process
        return w;
    }

private:
    const QString m_serverName;
};

}

// The service's side is a pipe written by the test: the client's calls block the test's thread
class VirusTotalManagerRpcTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void send(Control::Command cmd, quint32 requestId, const QVariantList &args = {});
    void sendNextResult(Control::Command cmd);
    void sendReport(const QString &appPath, VirusTotalReport::Status status);

    VirusTotalReport finishedReport(int index) const
    {
        return m_finished.at(index).at(1).value<VirusTotalReport>();
    }

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    QLocalServer m_server;
    QLocalSocket *m_socket = nullptr;

    const QString m_serverName =
            QString("FortVirusTotalTest%1").arg(QCoreApplication::applicationPid());

    RpcClientSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    RpcControlManager m_controlManager { m_serverName };
    DriverManager m_driverManager { nullptr, /*useDevice=*/false };
    RpcManager m_rpcManager;
    AppInfoManagerRpc m_appInfoManager { ":memory:", /*noCache=*/true };
    VirusTotalManagerRpc m_manager;

    QSignalSpy m_finished { &m_manager, &VirusTotalManager::checkFinished };
};

void VirusTotalManagerRpcTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ControlManager>(m_controlManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<RpcManager>(m_rpcManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);
    m_ioc.set<VirusTotalManager>(m_manager);

    ASSERT_TRUE(m_server.listen(m_serverName));

    m_manager.setUp(); // sets up the RpcManager too
    m_appInfoManager.setUp();

    ASSERT_TRUE(m_rpcManager.client()->isConnected());
    ASSERT_TRUE(QTest::qWaitFor([&] { return m_server.hasPendingConnections(); }));

    m_socket = m_server.nextPendingConnection();
    ASSERT_FALSE(m_server.hasPendingConnections());
}

void VirusTotalManagerRpcTest::TearDown()
{
    m_rpcManager.tearDown();
}

void VirusTotalManagerRpcTest::send(
        Control::Command cmd, quint32 requestId, const QVariantList &args)
{
    m_socket->write(ControlWorker::buildCommandData(cmd, requestId, args));
    m_socket->waitForBytesWritten();
}

// It's read by the next call
void VirusTotalManagerRpcTest::sendNextResult(Control::Command cmd)
{
    send(cmd, m_rpcManager.client()->lastRequestId() + 1);
}

void VirusTotalManagerRpcTest::sendReport(const QString &appPath, VirusTotalReport::Status status)
{
    VirusTotalReport report;
    report.status = status;

    send(Control::Rpc_VirusTotalManager_checkFinished, /*requestId=*/0,
            { appPath, QVariant(VirusTotalManagerRpc::reportToVarList(report)) });
}

TEST_F(VirusTotalManagerRpcTest, answered)
{
    sendNextResult(Control::Rpc_Result_Ok);
    m_manager.checkFile("a");
    ASSERT_FALSE(m_rpcManager.isResultTimedOut());
    ASSERT_TRUE(m_finished.isEmpty());

    sendReport("a", VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(m_finished.wait());
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusNotFound);
}

TEST_F(VirusTotalManagerRpcTest, refresh)
{
    for (const bool refresh : { false, true }) {
        sendNextResult(Control::Rpc_Result_Ok);
        m_manager.checkFile("a", refresh);

        const QByteArray commandData =
                ControlWorker::buildCommandData(Control::Rpc_VirusTotalManager_checkFile,
                        m_rpcManager.client()->lastRequestId(), { "a", refresh });

        QByteArray data;
        ASSERT_TRUE(QTest::qWaitFor([&] {
            data += m_socket->readAll();
            return data.endsWith(commandData);
        }));
    }
}

TEST_F(VirusTotalManagerRpcTest, refused)
{
    sendNextResult(Control::Rpc_Result_Error);
    m_manager.checkFile("a");

    ASSERT_EQ(m_finished.size(), 1);
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusRefused);

    sendNextResult(Control::Rpc_Result_Error);

    QString errorText = "Error";
    ASSERT_FALSE(m_appInfoManager.lookupContentHash("a", &errorText));
    ASSERT_TRUE(errorText.isEmpty());
}

// The busy service answers later
TEST_F(VirusTotalManagerRpcTest, timedOut)
{
    m_manager.checkFile("a");
    ASSERT_TRUE(m_rpcManager.isResultTimedOut());
    ASSERT_TRUE(m_finished.isEmpty());

    // The waited check may be asked for again
    const quint32 requestId = m_rpcManager.client()->lastRequestId();
    sendNextResult(Control::Rpc_Result_Ok);
    m_manager.checkFile("a");
    ASSERT_EQ(m_rpcManager.client()->lastRequestId(), requestId + 1);
    ASSERT_TRUE(m_finished.isEmpty());

    sendReport("a", VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(m_finished.wait());
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusNotFound);
}

TEST_F(VirusTotalManagerRpcTest, disconnected)
{
    sendNextResult(Control::Rpc_Result_Ok);
    m_manager.checkFile("a");
    ASSERT_TRUE(m_finished.isEmpty());

    QSignalSpy lookupsLost(&m_appInfoManager, &AppInfoManager::contentHashLookupsLost);

    m_server.close();
    m_socket->abort();

    ASSERT_TRUE(m_finished.wait());
    ASSERT_TRUE(QTest::qWaitFor([&] { return !lookupsLost.isEmpty(); }));
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusError);
    ASSERT_FALSE(finishedReport(0).errorText.isEmpty());

    // The service isn't available
    m_manager.checkFile("a");
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusError);
    ASSERT_FALSE(m_rpcManager.isResultTimedOut());
}
