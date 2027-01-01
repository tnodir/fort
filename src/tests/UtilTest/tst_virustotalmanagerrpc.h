#pragma once

#include <QSignalSpy>

#include <rpc/virustotalmanagerrpc.h>

#include "testrpcclient.h"

class VirusTotalManagerRpcTest : public RpcClientTest
{
    // Test interface
protected:
    void SetUp() override;

    void sendNextResult(Control::Command cmd);
    void sendReport(const QString &appPath, VirusTotalReport::Status status);

    VirusTotalReport finishedReport(int index) const
    {
        return m_finished.at(index).at(1).value<VirusTotalReport>();
    }

protected:
    VirusTotalManagerRpc m_manager;

    QSignalSpy m_finished { &m_manager, &VirusTotalManager::checkFinished };
};

void VirusTotalManagerRpcTest::SetUp()
{
    RpcClientTest::SetUp();

    m_ioc.set<VirusTotalManager>(m_manager);

    m_manager.setUp();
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

    stopServer();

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
