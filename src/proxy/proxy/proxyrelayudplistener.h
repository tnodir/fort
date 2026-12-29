#ifndef PROXYRELAYUDPLISTENER_H
#define PROXYRELAYUDPLISTENER_H

#include <QHash>

#include "proxyrelaylistener.h"
#include "proxyrelayudpassoc.h"

// Receives the redirected datagrams: relays them by the client address' associations
class ProxyRelayUdpListener : public ProxyRelayListener
{
public:
    explicit ProxyRelayUdpListener(ProxyRelayLoop *loop);

    // Posts the receive
    int postIdleOps() override;

    // From the listener's address to the client's one
    void sendTo(const char *data, int size, const SOCKADDR_INET &address);

    // The refused association's datagrams are dropped for a while
    void removeAssoc(const ProxyRelayUdpAssocKey &key, bool refused);

    // Forgets the refusals
    void proxiesChangeDone() override;

    // Detaches the associations: the loop closes them
    void close() override;

protected:
    int socketType() const override { return SOCK_DGRAM; }

    bool setupSocket() override;

    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;

private:
    // The redirect records and context
    static constexpr int controlSize = ProxyRelayUtil::redirectRecordsMaxSize + 256;

    // Peeks the next datagram: received into the loop's buffer by recvDatagram()
    bool postRecv();
    void recvDatagram();

    void processDatagram(const WSAMSG &msg, const char *data, int size);

    // Its records are parsed for a new association only; null of a refused one or of the proxy
    // refusing UDP
    ProxyRelayUdpAssoc *assocOf(
            const ProxyRelayUdpAssocKey &key, quint32 processId, const WSAMSG &msg);

    bool isRefused(const ProxyRelayUdpAssocKey &key);
    void addRefusal(const ProxyRelayUdpAssocKey &key);
    // Removes the expired refusals, else the earliest expiring one, to add a refusal
    void limitRefusals(quint64 now);

    // Each association holds its control connection to the proxy
    void closeLeastActiveAssoc();

private:
    bool m_recvPending = false;

    QHash<ProxyRelayUdpAssocKey, ProxyRelayUdpAssoc *> m_assocs;
    QHash<ProxyRelayUdpAssocKey, quint64> m_refusals; // their expiry: GetTickCount64()'s msec

    ProxyRelayOp m_recvOp;
};

#endif // PROXYRELAYUDPLISTENER_H
