#ifndef PROXYRELAYLISTENER_H
#define PROXYRELAYLISTENER_H

#include "proxyrelayio.h"

// Accepts the redirected connections on the loopback address
class ProxyRelayListener : public ProxyRelayIo
{
public:
    explicit ProxyRelayListener(ProxyRelayLoop *loop);
    ~ProxyRelayListener() override;

    SOCKET socket() const { return m_socket; }

    quint16 port() const { return m_port; }

    bool listen(bool isIPv6, quint16 port);

    // Posts the accepts: call after the socket's association with the completion port
    bool start();

    // Posts the accepts, which failed to be posted
    int postIdleAccepts();

    void close() override;

protected:
    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;

private:
    static constexpr int addressSize = sizeof(SOCKADDR_IN6) + 16;
    static constexpr int acceptOpsCount = 4;

    struct AcceptOp : ProxyRelayOp
    {
        SOCKET socket = INVALID_SOCKET;
        char addresses[2 * addressSize];
    };

    bool postAccept(AcceptOp &op);

private:
    quint16 m_port = 0;

    int m_family = AF_INET;

    SOCKET m_socket = INVALID_SOCKET;

    AcceptOp m_acceptOps[acceptOpsCount];
};

#endif // PROXYRELAYLISTENER_H
