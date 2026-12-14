#pragma once

#include <googletest.h>

#include <proxy/proxymanager.h>

TEST(ProxyRelayStatusTest, state)
{
    ProxyRelayStatus status;
    ASSERT_EQ(status.state(), ProxyRelayStatus::StateStopped);

    status.errorMessage = "Relay error";
    ASSERT_EQ(status.state(), ProxyRelayStatus::StateError);

    status.relayPorts.tcp_port4 = 1001;
    ASSERT_EQ(status.state(), ProxyRelayStatus::StateRunningWithErrors);

    status.relayPorts.tcp_port6 = 1002;
    status.relayPorts.udp_port4 = 1003;
    status.relayPorts.udp_port6 = 1004;
    status.errorMessage.clear();
    ASSERT_EQ(status.state(), ProxyRelayStatus::StateRunning);
}

TEST(ProxyRelayStatusTest, offListenersText)
{
    ProxyRelayStatus status;
    ASSERT_EQ(status.offListenersText(), "TCP IPv4, IPv6; UDP IPv4, IPv6");

    status.relayPorts.tcp_port4 = 1001;
    status.relayPorts.tcp_port6 = 1002;
    status.relayPorts.udp_port4 = 1003;
    ASSERT_EQ(status.offListenersText(), "UDP IPv6");

    status.relayPorts.tcp_port4 = 0;
    ASSERT_EQ(status.offListenersText(), "TCP IPv4; UDP IPv6");

    status.relayPorts.udp_port6 = 1004;
    status.relayPorts.tcp_port4 = 1001;
    ASSERT_EQ(status.offListenersText(), QString());
}

TEST(ProxyRelayStatusTest, proxyState)
{
    ProxyRelayStatus status;
    ASSERT_TRUE(status.proxyState(1).isEmpty());

    status.proxyStates = { { .proxyId = 1, .tunnelsCount = 2 },
        { .proxyId = 3, .udpAssocsCount = 1 } };
    ASSERT_EQ(status.proxyState(1).tunnelsCount, 2);
    ASSERT_EQ(status.proxyState(3).udpAssocsCount, 1);
    ASSERT_TRUE(status.proxyState(2).isEmpty());
}

TEST(ProxyRelayStatusTest, hasNewError)
{
    ProxyRelayStatus oldStatus;
    ProxyRelayStatus status;
    ASSERT_FALSE(status.hasNewError(oldStatus));

    status.errorMessage = "IPv6 UDP relay error";
    ASSERT_TRUE(status.hasNewError(oldStatus));

    // Repeated by a restart
    oldStatus = status;
    ASSERT_FALSE(status.hasNewError(oldStatus));

    status.errorMessage = "Relay error";
    ASSERT_TRUE(status.hasNewError(oldStatus));
}
