#include "proxycheck.h"

#include "socks5handshake.h"

namespace {

inline constexpr int defaultTimeoutMsec = 30 * 1000;

ProxyTarget checkTarget()
{
    ProxyTarget target;
    target.hostName = "example.com";
    target.port = 443;
    return target;
}
}

ProxyCheck::ProxyCheck(QObject *parent) : QObject(parent), m_timeoutMsec(defaultTimeoutMsec)
{
    m_timer.setSingleShot(true);

    connect(&m_timer, &QTimer::timeout, &m_tunnel, &ProxyTunnel::timeout);

    connect(&m_tunnel, &ProxyTunnel::opened, this, &ProxyCheck::tunnelOpened);
    connect(&m_tunnel, &ProxyTunnel::failed, this, &ProxyCheck::tunnelFailed);
}

void ProxyCheck::start(const ProxyServer &proxy, bool checkUdp)
{
    m_targetConnected = false;
    m_udpRefused = false;
    m_checkUdp = checkUdp && proxy.type == ProxyTypeSocks5;
    m_udpAssociating = false;
    m_latencyMsec = 0;
    m_errorMessage.clear();

    m_proxy = proxy;

    startTunnel(ProxyHandshake::create(proxy, checkTarget()));
}

void ProxyCheck::stop()
{
    m_timer.stop();
    m_tunnel.stop();
}

void ProxyCheck::startTunnel(std::unique_ptr<ProxyHandshake> handshake)
{
    // Of the fields
    if (!m_tunnel.start(m_proxy, std::move(handshake))) {
        fail(m_tunnel.errorMessage());
        return;
    }

    m_timer.start(m_timeoutMsec);
}

void ProxyCheck::tunnelOpened()
{
    if (m_udpAssociating) {
        finish(/*ok=*/true);
        return;
    }

    m_targetConnected = true;
    m_latencyMsec = m_tunnel.latencyMsec();

    if (!m_checkUdp) {
        finish(/*ok=*/true);
        return;
    }

    m_udpAssociating = true;

    startTunnel(Socks5Handshake::createUdpAssociate(m_proxy));
}

void ProxyCheck::tunnelFailed()
{
    m_udpRefused = m_tunnel.handshake()->isUdpRefused();

    fail(m_tunnel.errorMessage());
}

void ProxyCheck::fail(const QString &errorMessage)
{
    m_errorMessage = m_udpAssociating ? "UDP association: " + errorMessage : errorMessage;

    finish(/*ok=*/false);
}

void ProxyCheck::finish(bool ok)
{
    stop();

    emit finished(ok);
}
