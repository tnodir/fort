#include "proxyrelay.h"

#include "proxyrelayloop.h"

#include <mstcpip.h>

#include <common/fortconf.h>

namespace {

inline constexpr int redirectRecordsMaxSize = 4096;

QHostAddress redirectAddress(const FORT_PROXY_REDIRECT_CONTEXT &ctx)
{
    if (ctx.is_ipv6) {
        return QHostAddress(reinterpret_cast<const quint8 *>(ctx.remote_ip.v6.data));
    }

    return QHostAddress(ctx.remote_ip.v4);
}

bool queryRedirectContext(SOCKET socket, FORT_PROXY_REDIRECT_CONTEXT &ctx)
{
    DWORD bytes = 0;

    return WSAIoctl(socket, SIO_QUERY_WFP_CONNECTION_REDIRECT_CONTEXT, nullptr, 0, &ctx,
                   sizeof(ctx), &bytes, nullptr, nullptr)
            == 0
            && bytes == sizeof(ctx);
}

bool queryRedirectRecords(SOCKET socket, QByteArray &records)
{
    records.resize(redirectRecordsMaxSize);

    DWORD bytes = 0;

    if (WSAIoctl(socket, SIO_QUERY_WFP_CONNECTION_REDIRECT_RECORDS, nullptr, 0, records.data(),
                DWORD(records.size()), &bytes, nullptr, nullptr)
            != 0)
        return false;

    records.resize(bytes);

    return true;
}

}

ProxyRelay::ProxyRelay() : m_loop(new ProxyRelayLoop(this)) { }

ProxyRelay::~ProxyRelay() = default;

bool ProxyRelay::isRunning() const
{
    return m_loop->isRunning();
}

QString ProxyRelay::errorString() const
{
    return m_loop->errorString();
}

bool ProxyRelay::listen(bool isIPv6, quint16 port)
{
    return m_loop->listen(isIPv6, port);
}

quint16 ProxyRelay::listenPort(bool isIPv6) const
{
    return m_loop->listenPort(isIPv6);
}

void ProxyRelay::setHandshakeTimeout(int msec)
{
    m_loop->setHandshakeTimeout(msec);
}

bool ProxyRelay::start()
{
    return m_loop->start();
}

void ProxyRelay::stop()
{
    m_loop->stop();
}

void ProxyRelay::setProxies(const QList<ProxyServer> &proxies)
{
    QMutexLocker locker(&m_proxiesMutex);

    m_proxies = proxies;
}

bool ProxyRelay::proxyById(quint8 id, ProxyServer &proxy) const
{
    QMutexLocker locker(&m_proxiesMutex);

    for (const ProxyServer &p : m_proxies) {
        if (p.id == id) {
            proxy = p;
            return true;
        }
    }

    return false;
}

qintptr ProxyRelay::createAcceptSocket(int family) const
{
    return qintptr(ProxyRelayUtil::createSocket(family));
}

bool ProxyRelay::queryRedirect(qintptr socket, ProxyRedirect &redirect) const
{
    FORT_PROXY_REDIRECT_CONTEXT ctx;

    if (!queryRedirectContext(SOCKET(socket), ctx)
            || !queryRedirectRecords(SOCKET(socket), redirect.records))
        return false;

    redirect.proxyId = ctx.proxy_id;
    redirect.processId = ctx.process_id;

    redirect.target.port = ctx.remote_port;
    redirect.target.address = redirectAddress(ctx);

    return true;
}
