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

    void removeAssoc(const ProxyRelayUdpAssocKey &key);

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

    // Its records are parsed for a new association only
    ProxyRelayUdpAssoc *assocOf(const ProxyRelayUdpAssocKey &key, const WSAMSG &msg);

    // Each association holds its control connection to the proxy
    void closeLeastActiveAssoc();

private:
    bool m_recvPending = false;

    QHash<ProxyRelayUdpAssocKey, ProxyRelayUdpAssoc *> m_assocs;

    ProxyRelayOp m_recvOp;
};

#endif // PROXYRELAYUDPLISTENER_H
