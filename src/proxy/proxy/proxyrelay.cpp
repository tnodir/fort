#include "proxyrelay.h"

#include <QDateTime>

#include <algorithm>

#include "proxyrelayloop.h"

#include <mstcpip.h>

namespace {

// The other connections' results, following from the loop, don't replace its error for this time
inline constexpr qint64 loopErrorMsec = 10 * 1000;

bool isLoopErrorKept(const ProxyRelayProxyState &state, qint64 now)
{
    return state.looped && now - state.errorTime < loopErrorMsec;
}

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
    char buf[ProxyRelayUtil::redirectRecordsMaxSize];
    DWORD bytes = 0;

    if (WSAIoctl(socket, SIO_QUERY_WFP_CONNECTION_REDIRECT_RECORDS, nullptr, 0, buf, sizeof(buf),
                &bytes, nullptr, nullptr)
            != 0)
        return false;

    records = QByteArray(buf, int(bytes));

    return true;
}

void fillRedirect(const FORT_PROXY_REDIRECT_CONTEXT &ctx, ProxyRedirect &redirect)
{
    redirect.proxyId = ctx.proxy_id;
    redirect.processId = ctx.process_id;

    redirect.target.port = ctx.remote_port;
    redirect.target.address = redirectAddress(ctx);
}

// The IPV6_* redirect messages have the same types
bool isIpCmsg(const WSACMSGHDR *cmsg, int type)
{
    if (cmsg->cmsg_level != IPPROTO_IP && cmsg->cmsg_level != IPPROTO_IPV6)
        return false;

    return cmsg->cmsg_type == type;
}

// Of the control data's message of the type: empty when there is none
QByteArrayView findCmsgData(const char *control, int controlSize, int type)
{
    WSAMSG msg = {};
    msg.Control = { .len = ULONG(controlSize), .buf = const_cast<char *>(control) };

    for (WSACMSGHDR *cmsg = WSA_CMSG_FIRSTHDR(&msg); cmsg; cmsg = WSA_CMSG_NXTHDR(&msg, cmsg)) {
        // Else the loop doesn't advance
        if (cmsg->cmsg_len < WSA_CMSG_LEN(0))
            break;

        if (!isIpCmsg(cmsg, type))
            continue;

        const auto data = reinterpret_cast<const char *>(WSA_CMSG_DATA(cmsg));
        const int size = int(cmsg->cmsg_len) - int(data - reinterpret_cast<const char *>(cmsg));

        return QByteArrayView(data, size);
    }

    return {};
}

// Of the new proxies' ids absent in the old ones
bool hasAddedProxies(const QList<ProxyServer> &oldProxies, const QList<ProxyServer> &proxies)
{
    for (const ProxyServer &proxy : proxies) {
        if (ProxyServer::indexById(oldProxies, proxy.id) < 0)
            return true;
    }

    return false;
}

// Of the old proxy: removed or with another server
bool isChangedServer(const ProxyServer &oldProxy, const QList<ProxyServer> &proxies)
{
    const int index = ProxyServer::indexById(proxies, oldProxy.id);

    return index < 0 || !proxies[index].isSameServer(oldProxy);
}

// Of the old proxies: removed or with another server
bool hasChangedServers(const QList<ProxyServer> &oldProxies, const QList<ProxyServer> &proxies)
{
    return std::any_of(oldProxies.cbegin(), oldProxies.cend(),
            [&](const ProxyServer &oldProxy) { return isChangedServer(oldProxy, proxies); });
}

}

ProxyRelay::ProxyRelay() : m_loop(new ProxyRelayLoop(this)) { }

ProxyRelay::~ProxyRelay() = default;

bool ProxyRelay::isRunning() const
{
    return m_loop->isRunning();
}

bool ProxyRelay::isFailed() const
{
    return m_loop->isFailed();
}

QString ProxyRelay::errorString() const
{
    return m_loop->errorString();
}

bool ProxyRelay::listen(bool isIPv6, bool isUdp, quint16 port)
{
    return m_loop->listen(isIPv6, isUdp, port);
}

quint16 ProxyRelay::listenPort(bool isIPv6, bool isUdp) const
{
    return m_loop->listenPort(isIPv6, isUdp);
}

void ProxyRelay::setHandshakeTimeout(int msec)
{
    m_loop->setHandshakeTimeout(msec);
}

void ProxyRelay::setUdpAssocsMaxCount(int count)
{
    m_loop->setUdpAssocsMaxCount(count);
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
    if (replaceProxies(proxies)) {
        m_loop->postProxiesChanged();
    }
}

bool ProxyRelay::proxyById(quint8 id, ProxyServer &proxy) const
{
    QMutexLocker locker(&m_proxiesMutex);

    const int index = ProxyServer::indexById(m_proxies, id);
    if (index < 0)
        return false;

    proxy = m_proxies[index];

    return true;
}

QList<ProxyRelayProxyState> ProxyRelay::takeProxyStates()
{
    QMutexLocker locker(&m_proxyStatesMutex);

    m_proxyStatesChanged = false;

    QList<ProxyRelayProxyState> proxyStates;

    for (const ProxyRelayProxyState &state : m_proxyStates) {
        if (!state.isEmpty()) {
            proxyStates.append(state);
        }
    }

    return proxyStates;
}

bool ProxyRelay::isProxyUdpRefused(quint8 proxyId) const
{
    return ProxyServer::isIdValid(proxyId) && (m_udpRefusedMask & ProxyServer::idBit(proxyId)) != 0;
}

void ProxyRelay::clearProxyErrors(quint8 proxyId)
{
    if (!ProxyServer::isIdValid(proxyId))
        return;

    m_udpRefusedMask &= ~ProxyServer::idBit(proxyId);

    updateProxyState(proxyId, [](ProxyRelayProxyState &state) { state.clearErrors(); });
}

void ProxyRelay::clearProxiesErrors()
{
    for (quint8 proxyId = 1; proxyId <= FORT_CONF_PROXY_MAX; ++proxyId) {
        clearProxyErrors(proxyId);
    }
}

void ProxyRelay::proxyTunnelStarted(quint8 proxyId, bool isUdp)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    updateProxyState(proxyId, [&](ProxyRelayProxyState &state) {
        state.failed = isLoopErrorKept(state, now);
        ++(isUdp ? state.udpAssocsCount : state.tunnelsCount);
    });
}

void ProxyRelay::proxyTunnelClosed(quint8 proxyId, bool isUdp)
{
    updateProxyState(proxyId, [&](ProxyRelayProxyState &state) {
        --(isUdp ? state.udpAssocsCount : state.tunnelsCount);
    });
}

void ProxyRelay::proxyConnFailed(quint8 proxyId, const QString &errorMessage)
{
    setProxyError(proxyId, /*failed=*/true, errorMessage);
}

void ProxyRelay::proxyTargetFailed(quint8 proxyId, const QString &errorMessage)
{
    setProxyError(proxyId, /*failed=*/false, errorMessage);
}

void ProxyRelay::proxyUdpRefused(quint8 proxyId)
{
    if (!ProxyServer::isIdValid(proxyId))
        return;

    m_udpRefusedMask |= ProxyServer::idBit(proxyId);

    updateProxyState(proxyId, [](ProxyRelayProxyState &state) { state.udpRefused = true; });
}

void ProxyRelay::proxyLooped(quint8 proxyId, const QString &errorMessage)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    updateProxyState(proxyId, [&](ProxyRelayProxyState &state) {
        state.failed = true;
        state.looped = true;
        state.errorTime = now;
        state.errorMessage = errorMessage;
    });
}

bool ProxyRelay::isProcessListening(
        quint32 processId, const QHostAddress &address, quint16 port) const
{
    return m_processListeningFunc && m_processListeningFunc(processId, address, port);
}

void ProxyRelay::loopFailed() const
{
    if (m_failedHandler) {
        m_failedHandler();
    }
}

bool ProxyRelay::replaceProxies(const QList<ProxyServer> &proxies)
{
    QMutexLocker locker(&m_proxiesMutex);

    // An added proxy may be of the refused UDP associations; the refreshed addresses of the same
    // server aren't a change by isSameServer(): its connections are kept
    const bool changed =
            hasAddedProxies(m_proxies, proxies) || hasChangedServers(m_proxies, proxies);

    if (changed) {
        clearChangedProxiesErrors(m_proxies, proxies);
    }

    m_proxies = proxies;

    return changed;
}

void ProxyRelay::clearChangedProxiesErrors(
        const QList<ProxyServer> &oldProxies, const QList<ProxyServer> &proxies)
{
    for (const ProxyServer &oldProxy : oldProxies) {
        if (isChangedServer(oldProxy, proxies)) {
            clearProxyErrors(oldProxy.id);
        }
    }
}

void ProxyRelay::setProxyError(quint8 proxyId, bool failed, const QString &errorMessage)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    updateProxyState(proxyId, [&](ProxyRelayProxyState &state) {
        if (isLoopErrorKept(state, now))
            return;

        state.failed = failed;
        state.looped = false;
        state.errorTime = now;
        state.errorMessage = errorMessage;
    });
}

void ProxyRelay::updateProxyState(
        quint8 proxyId, const std::function<void(ProxyRelayProxyState &state)> &update)
{
    if (!ProxyServer::isIdValid(proxyId))
        return;

    {
        QMutexLocker locker(&m_proxyStatesMutex);

        ProxyRelayProxyState &state = m_proxyStates[proxyId - 1];
        state.proxyId = proxyId;

        update(state);

        if (std::exchange(m_proxyStatesChanged, true))
            return; // not taken yet
    }

    if (m_proxyStatesChangedHandler) {
        m_proxyStatesChangedHandler();
    }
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

    fillRedirect(ctx, redirect);

    return true;
}

bool ProxyRelay::datagramRedirect(
        const char *control, int controlSize, ProxyRedirect &redirect) const
{
    const QByteArrayView data = findCmsgData(control, controlSize, IP_WFP_REDIRECT_CONTEXT);

    FORT_PROXY_REDIRECT_CONTEXT ctx;
    if (data.size() != qsizetype(sizeof(ctx)))
        return false;

    memcpy(&ctx, data.constData(), sizeof(ctx));

    fillRedirect(ctx, redirect);

    return true;
}

QByteArray ProxyRelay::datagramRecords(const char *control, int controlSize)
{
    return findCmsgData(control, controlSize, IP_WFP_REDIRECT_RECORDS).toByteArray();
}
