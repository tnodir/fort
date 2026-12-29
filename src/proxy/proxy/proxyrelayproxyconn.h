#ifndef PROXYRELAYPROXYCONN_H
#define PROXYRELAYPROXYCONN_H

#include "proxyhandshake.h"
#include "proxyrelayloop.h"
#include "proxyrelaypipe.h"

// A connection to the proxy: connects to its addresses in turn, then passes its handshake
class ProxyRelayProxyConn : public ProxyRelayIo
{
public:
    explicit ProxyRelayProxyConn(
            ProxyRelayLoop *loop, int downHeldBufferSize = ProxyRelayPipe::defaultHeldBufferSize);
    ~ProxyRelayProxyConn() override;

    // Called by the loop
    void timerExpired();

    // Closes the connection of a removed proxy or of its old server
    void proxiesChanged() override;

protected:
    enum OpType : qint8 {
        OpConnect = 0,
        OpHandshakeSend,
        OpDownRecv,
        OpDownSend,
        OpProxyConnTypeCount, // of the derived classes' operations
    };

    const ProxyServer &proxy() const { return m_proxy; }

    // Of the connected proxy socket
    const QHostAddress &proxyAddress() const { return m_proxy.addresses.at(m_addressIndex - 1); }

    SOCKET proxySocket() const { return m_proxySocket; }

    // Till the tunnel is started
    const ProxyHandshake *handshake() const { return m_handshake.get(); }

    // proxy -> client
    ProxyRelayPipe &down() { return m_down; }

    bool isTunnel() const { return m_state == StateTunnel; }

    // Its started tunnel is counted as a UDP association in the proxy's state
    virtual bool isUdpAssoc() const { return false; }

    // The connection's process is the program's one
    bool setupProxy(quint8 proxyId, quint32 processId, const QByteArray &records);

    void connectProxy();

    void startTimer(int msec);
    void stopTimer();

    // The handshake's timeout by default
    virtual void timedOut();

    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;

    // Of the proxy's socket before the tunnel
    bool isHandshakeOp(const ProxyRelayOp *op) const;

    // Of the derived classes' operations too: false on an error
    virtual bool processOp(ProxyRelayOp *op, DWORD bytes);

    virtual std::unique_ptr<ProxyHandshake> createHandshake() const = 0;

    // After the handshake's done
    virtual bool startTunnel() = 0;

    // Of the down pipe's data after the handshake
    virtual bool tunnelReceived() = 0;

    // Marks closed, resets or closes the proxy's socket
    void closeProxyConn(bool reset);

    // Sets the proxy's state's error: before the close()
    void connFailed(const QString &errorMessage);

    // Sets the proxy's state's error of the target, clears its failure: before the close()
    void targetFailed(const QString &errorMessage);

    // Sets the proxy's state by the failed handshake
    virtual void handshakeFailed();

private:
    enum State : qint8 {
        StateConnect = 0,
        StateHandshake,
        StateTunnel,
    };

    void connectCompleted(int error);

    // The relayed connection is of the proxy's own program: it would be relayed endlessly
    bool isLooped() const;
    void looped();

    bool handshakeSent(DWORD bytes);
    bool downReceived();

    void connectNext();
    bool startConnect(const QHostAddress &address);
    bool setupProxySocket(int family);
    bool postConnect(const SOCKADDR_STORAGE &sa, int saLen);

    bool startHandshake();
    bool sendHandshakeOutput();
    bool processHandshakeReply();
    bool isHandshakeFailed();
    bool tryStartTunnel();

private:
    State m_state = StateConnect;

    bool m_handshakeSending = false;
    bool m_timerActive = false;
    bool m_tunnelCounted = false; // in the proxy's state

    quint32 m_processId = 0;

    int m_addressIndex = 0;
    int m_connectError = 0; // of the last address

    SOCKET m_proxySocket = INVALID_SOCKET;

    ProxyRelayLoop::Timers::iterator m_timer;

    ProxyServer m_proxy;
    QByteArray m_records; // till connected

    std::unique_ptr<ProxyHandshake> m_handshake;
    QByteArray m_handshakeOutput; // being sent

    ProxyRelayOp m_connectOp;
    ProxyRelayOp m_handshakeSendOp;

    ProxyRelayPipe m_down;
};

#endif // PROXYRELAYPROXYCONN_H
