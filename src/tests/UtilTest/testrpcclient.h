#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/confmanager.h>
#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <rpc/appinfomanagerrpc.h>
#include <rpc/dnsmanagerrpc.h>
#include <rpc/rpcmanager.h>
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
class RpcClientTest : public Test
{
    // Test interface
protected:
    void SetUp() override;
    void TearDown() override;

    void send(Control::Command cmd, quint32 requestId, const QVariantList &args = {});

    // The client can't reconnect
    void stopServer();

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    QLocalServer m_server;
    QLocalSocket *m_socket = nullptr;

    const QString m_serverName =
            QString("FortRpcClientTest%1").arg(QCoreApplication::applicationPid());

    RpcClientSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    RpcControlManager m_controlManager { m_serverName };
    DnsManagerRpc m_dnsManager;
    DriverManager m_driverManager { nullptr, /*useDevice=*/false };
    RpcManager m_rpcManager;
    AppInfoManagerRpc m_appInfoManager { ":memory:", /*noCache=*/true };
};

void RpcClientTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ControlManager>(m_controlManager);
    m_ioc.set<DnsManager>(m_dnsManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<RpcManager>(m_rpcManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);

    ASSERT_TRUE(m_server.listen(m_serverName));

    Fort::dependency<RpcManager>(); // sets it up
    m_appInfoManager.setUp();

    ASSERT_TRUE(m_rpcManager.client()->isConnected());
    ASSERT_TRUE(QTest::qWaitFor([&] { return m_server.hasPendingConnections(); }));

    m_socket = m_server.nextPendingConnection();
    ASSERT_FALSE(m_server.hasPendingConnections());
}

void RpcClientTest::TearDown()
{
    m_rpcManager.tearDown();
}

void RpcClientTest::send(Control::Command cmd, quint32 requestId, const QVariantList &args)
{
    m_socket->write(ControlWorker::buildCommandData(cmd, requestId, args));
    m_socket->waitForBytesWritten();
}

void RpcClientTest::stopServer()
{
    m_server.close();
    m_socket->abort();
}
