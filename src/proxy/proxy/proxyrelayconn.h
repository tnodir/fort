#ifndef PROXYRELAYCONN_H
#define PROXYRELAYCONN_H

#include "proxyhandshake.h"
#include "proxyrelayloop.h"
#include "proxyrelaypipe.h"

// A redirected connection relayed through its proxy
class ProxyRelayConn : public ProxyRelayIo
{
public:
    explicit ProxyRelayConn(ProxyRelayLoop *loop, SOCKET client);
    ~ProxyRelayConn() override;

    void start();

    // Resets both sides
    void close() override;

    void handshakeTimedOut();

protected:
    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;

private:
    enum State : qint8 {
        StateConnect = 0,
        StateHandshake,
        StateTunnel,
    };

    enum OpType : qint8 {
        OpConnect = 0,
        OpHandshakeSend,
        OpUpRecv,
        OpUpSend,
        OpDownRecv,
        OpDownSend,
    };

    bool setupRedirect();
    bool setupClient();

    void connectNext();
    bool startConnect(const QHostAddress &address);
    bool setupProxySocket(int family);
    bool postConnect(const SOCKADDR_STORAGE &sa, int saLen);
    void connectCompleted(int error);

    bool startHandshake();
    void startHandshakeTimer();
    void stopHandshakeTimer();
    bool sendHandshakeOutput();
    bool handshakeSent(DWORD bytes);
    bool processHandshakeReply();
    bool tryStartTunnel();

    bool processOp(ProxyRelayOp *op, DWORD bytes);
    bool downReceived(DWORD bytes);

    void closeGracefully();

private:
    State m_state = StateConnect;

    bool m_handshakeSending = false;
    bool m_handshakeTimed = false;

    int m_addressIndex = 0;

    SOCKET m_client = INVALID_SOCKET;
    SOCKET m_proxySocket = INVALID_SOCKET;

    ProxyRelayLoop::HandshakeTimers::iterator m_handshakeTimer;

    ProxyServer m_proxy;
    ProxyTarget m_target;
    QByteArray m_records;

    std::unique_ptr<ProxyHandshake> m_handshake;
    QByteArray m_handshakeOutput; // being sent

    ProxyRelayOp m_connectOp;
    ProxyRelayOp m_handshakeSendOp;

    ProxyRelayPipe m_up; // client -> proxy
    ProxyRelayPipe m_down; // proxy -> client
};

#endif // PROXYRELAYCONN_H
