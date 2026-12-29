#ifndef PROXYRELAYUDPASSOC_H
#define PROXYRELAYUDPASSOC_H

#include <QHashFunctions>

#include "proxyrelayproxyconn.h"

class ProxyRelayUdpListener;

// Of the client's address and the proxy
struct ProxyRelayUdpAssocKey
{
    quint8 proxyId;

    SOCKADDR_INET clientAddress;

    static ProxyRelayUdpAssocKey make(const SOCKADDR *address, int addressSize, quint8 proxyId);

    bool operator==(const ProxyRelayUdpAssocKey &other) const
    {
        return proxyId == other.proxyId
                && memcmp(&clientAddress, &other.clientAddress, sizeof(clientAddress)) == 0;
    }
};

inline size_t qHash(const ProxyRelayUdpAssocKey &key, size_t seed = 0)
{
    return qHashBits(&key.clientAddress, sizeof(key.clientAddress), seed ^ key.proxyId);
}

// A SOCKS5 UDP association of the client's address: relays its datagrams through the proxy's UDP
// relay while the control connection is open; waits for the proxy's datagrams by a zero-length
// peek, so has no receive buffer
class ProxyRelayUdpAssoc : public ProxyRelayProxyConn
{
public:
    explicit ProxyRelayUdpAssoc(ProxyRelayLoop *loop, ProxyRelayUdpListener *listener,
            const ProxyRelayUdpAssocKey &key);
    ~ProxyRelayUdpAssoc() override;

    // Of the last datagram: GetTickCount64()'s msec
    quint64 lastActivity() const { return m_lastActivity; }

    // Of the closed listener
    void detachListener() { m_listener = nullptr; }

    // The records are set on the datagrams to the proxy
    void start(quint32 processId, const QByteArray &records);

    // Queued till the association is started
    void sendUp(const ProxyTarget &target, const char *data, int size);

    // Removes itself from the listener: refused before its UDP relay is set up
    void close() override;

protected:
    bool isUdpAssoc() const override { return true; }

    bool processOp(ProxyRelayOp *op, DWORD bytes) override;

    // The idle timeout in the tunnel
    void timedOut() override;

    // The proxy's refusal of UDP isn't an error of its connection
    void handshakeFailed() override;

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
    int m_pendingDatagramsSize = 0; // of m_pendingDatagrams

    SOCKET m_udpSocket = INVALID_SOCKET;

    quint64 m_lastActivity = 0; // GetTickCount64()'s msec

    ProxyRelayUdpListener *m_listener = nullptr;

    ProxyRelayUdpAssocKey m_key;

    QByteArray m_records; // till the UDP socket's set up
    QByteArray m_recordsControl;

    QList<QByteArray> m_pendingDatagrams;

    ProxyRelayOp m_udpRecvOp;
};

#endif // PROXYRELAYUDPASSOC_H
