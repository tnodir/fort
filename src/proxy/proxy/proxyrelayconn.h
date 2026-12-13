#ifndef PROXYRELAYCONN_H
#define PROXYRELAYCONN_H

#include "proxyrelayproxyconn.h"

// A redirected connection relayed through its proxy
class ProxyRelayConn : public ProxyRelayProxyConn
{
public:
    explicit ProxyRelayConn(ProxyRelayLoop *loop, SOCKET client);
    ~ProxyRelayConn() override;

    void start();

    // Resets both sides
    void close() override;

protected:
    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;
    bool processOp(ProxyRelayOp *op, DWORD bytes) override;

    std::unique_ptr<ProxyHandshake> createHandshake() const override;

    bool startTunnel() override;
    bool tunnelReceived() override;

private:
    enum OpType : qint8 {
        OpUpRecv = OpProxyConnTypeCount,
        OpUpSend,
    };

    bool setupRedirect();
    bool setupClient();

    void closeGracefully();

private:
    SOCKET m_client = INVALID_SOCKET;

    ProxyTarget m_target;

    ProxyRelayPipe m_up; // client -> proxy
};

#endif // PROXYRELAYCONN_H
