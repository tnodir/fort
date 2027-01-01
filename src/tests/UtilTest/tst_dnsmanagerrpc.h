#pragma once

#include <QSignalSpy>

#include "testrpcclient.h"

class DnsManagerRpcTest : public RpcClientTest
{
};

TEST_F(DnsManagerRpcTest, disconnected)
{
    QSignalSpy statusChanged(&m_dnsManager, &DnsManager::statusChanged);

    send(Control::Rpc_DnsManager_updateState, /*requestId=*/0,
            { int(DnsForwarderStatus::StatusListenError), "Error" });
    ASSERT_TRUE(statusChanged.wait());
    ASSERT_EQ(m_dnsManager.status().status, DnsForwarderStatus::StatusListenError);
    ASSERT_EQ(m_dnsManager.status().errorMessage, "Error");

    stopServer();

    ASSERT_TRUE(statusChanged.wait());
    ASSERT_EQ(m_dnsManager.status().status, DnsForwarderStatus::StatusOff);
    ASSERT_TRUE(m_dnsManager.status().errorMessage.isEmpty());
}
