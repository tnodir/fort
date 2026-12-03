#include "proxyhandshake.h"

#include "httpconnecthandshake.h"
#include "socks5handshake.h"

ProxyHandshake::ProxyHandshake(const ProxyServer &proxy, const ProxyTarget &target) :
    m_userName(proxy.userName), m_password(proxy.password), m_target(target)
{
}

QByteArray ProxyHandshake::takeOutput()
{
    return std::exchange(m_output, {});
}

int ProxyHandshake::processInput(const char *data, int size)
{
    m_input.append(data, size);

    while (m_status == StatusProgress) {
        const int replySize = processReply();
        if (replySize == 0)
            break;

        m_input.remove(0, replySize);
    }

    if (m_status != StatusDone)
        return size;

    // The input before this data held an incomplete reply: the rest is this data's tail
    const int consumed = size - m_input.size();
    m_input.clear();

    return consumed;
}

std::unique_ptr<ProxyHandshake> ProxyHandshake::create(
        const ProxyServer &proxy, const ProxyTarget &target)
{
    if (proxy.type == ProxyTypeHttp) {
        return std::make_unique<HttpConnectHandshake>(proxy, target);
    }

    return std::make_unique<Socks5Handshake>(proxy, target);
}

void ProxyHandshake::setFailed(const QString &errorString)
{
    m_status = StatusFailed;
    m_errorString = errorString;
}
