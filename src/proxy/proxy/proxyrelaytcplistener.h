#ifndef PROXYRELAYTCPLISTENER_H
#define PROXYRELAYTCPLISTENER_H

#include "proxyrelaylistener.h"

// Accepts the redirected connections
class ProxyRelayTcpListener : public ProxyRelayListener
{
public:
    explicit ProxyRelayTcpListener(ProxyRelayLoop *loop);

    // Posts the accepts
    int postIdleOps() override;

    // Closes the accepts' sockets too: a failed loop's shutdown doesn't delete the listener
    void close() override;

protected:
    int socketType() const override { return SOCK_STREAM; }

    bool setupSocket() override;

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
    AcceptOp m_acceptOps[acceptOpsCount];
};

#endif // PROXYRELAYTCPLISTENER_H
