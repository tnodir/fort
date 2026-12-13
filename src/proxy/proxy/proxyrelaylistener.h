#ifndef PROXYRELAYLISTENER_H
#define PROXYRELAYLISTENER_H

#include "proxyrelayio.h"

// Receives the redirected connections or datagrams on the loopback address
class ProxyRelayListener : public ProxyRelayIo
{
public:
    explicit ProxyRelayListener(ProxyRelayLoop *loop);
    ~ProxyRelayListener() override;

    SOCKET socket() const { return m_socket; }

    quint16 port() const { return m_port; }

    bool listen(bool isIPv6, quint16 port);

    // Posts the receives: call after the socket's association with the completion port
    bool start();

    // Posts the receives, which failed to be posted; returns the pending ones' count
    virtual int postIdleOps() = 0;

    // After the connections' proxiesChanged()
    virtual void proxiesChangeDone() { }

    void close() override;

protected:
    int family() const { return m_family; }

    virtual int socketType() const = 0;

    // Of the bound socket
    virtual bool setupSocket() = 0;

private:
    quint16 m_port = 0;

    int m_family = AF_INET;

    SOCKET m_socket = INVALID_SOCKET;
};

#endif // PROXYRELAYLISTENER_H
