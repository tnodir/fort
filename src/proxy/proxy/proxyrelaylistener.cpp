#include "proxyrelaylistener.h"

ProxyRelayListener::ProxyRelayListener(ProxyRelayLoop *loop) : ProxyRelayIo(loop) { }

ProxyRelayListener::~ProxyRelayListener()
{
    ProxyRelayUtil::closeSocket(m_socket);
}

bool ProxyRelayListener::listen(bool isIPv6, quint16 port)
{
    m_family = isIPv6 ? AF_INET6 : AF_INET;

    m_socket = ProxyRelayUtil::createSocket(m_family, socketType());
    if (m_socket == INVALID_SOCKET)
        return false;

    if (!ProxyRelayUtil::setExclusiveAddrUse(m_socket))
        return false;

    const QHostAddress address = isIPv6 ? QHostAddress::LocalHostIPv6 : QHostAddress::LocalHost;

    if (!(ProxyRelayUtil::bindAddress(m_socket, address, port) && setupSocket()))
        return false;

    m_port = ProxyRelayUtil::localPort(m_socket);

    return m_port != 0;
}

bool ProxyRelayListener::start()
{
    return postIdleOps() != 0;
}

void ProxyRelayListener::close()
{
    setClosed();

    ProxyRelayUtil::closeSocket(m_socket);
}
