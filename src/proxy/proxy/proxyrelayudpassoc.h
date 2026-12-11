#ifndef PROXYRELAYUDPASSOC_H
#define PROXYRELAYUDPASSOC_H

#include "proxyrelayproxyconn.h"

class ProxyRelayUdpListener;

// A SOCKS5 UDP association of the client's address: relays its datagrams through the proxy's UDP
// relay while the control connection is open; waits for the proxy's datagrams by a zero-length
// peek, so has no receive buffer
class ProxyRelayUdpAssoc : public ProxyRelayProxyConn
{
public:
    explicit ProxyRelayUdpAssoc(ProxyRelayLoop *loop, ProxyRelayUdpListener *listener,
            const QByteArray &clientAddress, quint8 proxyId);
    ~ProxyRelayUdpAssoc() override;

    static QByteArray makeKey(const QByteArray &clientAddress, quint8 proxyId);
    QByteArray key() const { return makeKey(m_clientAddress, m_proxyId); }

    // Of the closed listener
    void detachListener() { m_listener = nullptr; }

    // The records are set on the datagrams to the proxy
    void start(const QByteArray &records);

    // Queued till the association is started
    void sendUp(const ProxyTarget &target, const char *data, int size);

    // Removes itself from the listener
    void close() override;

protected:
    bool processOp(ProxyRelayOp *op, DWORD bytes) override;

    // The idle timeout in the tunnel
    void timedOut() override;

    std::unique_ptr<ProxyHandshake> createHandshake() const override;

    bool startTunnel() override;
    bool tunnelReceived() override;

private:
    enum OpType : qint8 {
        OpUdpRecv = OpProxyConnTypeCount,
    };

    QHostAddress relayAddress(const ProxyTarget &bound) const;

    bool setupUdpSocket(const ProxyTarget &bound);
    bool postUdpRecv();
    // Receives a datagram into the loop's relay buffer
    bool udpReceived();
    void sendDown(const char *data, int size);

    void queueDatagram(const QByteArray &datagram);
    void sendPendingDatagrams();
    void sendDatagram(std::initializer_list<QByteArrayView> parts);

private:
    quint8 m_proxyId = 0;

    int m_pendingDatagramsSize = 0; // of m_pendingDatagrams

    SOCKET m_udpSocket = INVALID_SOCKET;

    quint64 m_lastActivity = 0; // GetTickCount64()'s msec

    ProxyRelayUdpListener *m_listener = nullptr;

    QByteArray m_clientAddress;
    QByteArray m_records;
    QByteArray m_recordsControl;

    QList<QByteArray> m_pendingDatagrams;

    ProxyRelayOp m_udpRecvOp;
};

#endif // PROXYRELAYUDPASSOC_H
