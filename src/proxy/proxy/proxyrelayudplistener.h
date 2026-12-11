#ifndef PROXYRELAYUDPLISTENER_H
#define PROXYRELAYUDPLISTENER_H

#include <QHash>

#include "proxyredirect.h"
#include "proxyrelaylistener.h"

class ProxyRelayUdpAssoc;

// Receives the redirected datagrams: relays them by the client address' associations
class ProxyRelayUdpListener : public ProxyRelayListener
{
public:
    explicit ProxyRelayUdpListener(ProxyRelayLoop *loop);

    // Posts the receives
    int postIdleOps() override;

    // From the listener's address to the client's one
    void sendTo(const char *data, int size, const QByteArray &address);

    void removeAssoc(const QByteArray &key);

    // Detaches the associations: the loop closes them
    void close() override;

protected:
    int socketType() const override { return SOCK_DGRAM; }

    bool setupSocket() override;

    void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) override;

private:
    static constexpr int recvOpsCount = 4;
    // The redirect records and context
    static constexpr int controlSize = ProxyRelayUtil::redirectRecordsMaxSize + 256;
    static constexpr int dataSize = 64 * 1024;

    struct RecvOp : ProxyRelayOp
    {
        bool pending = false;
        WSAMSG msg;
        WSABUF buf;
        SOCKADDR_STORAGE from;
        char control[controlSize];
        char data[dataSize];
    };

    bool postRecv(RecvOp &op);

    void processDatagram(const RecvOp &op, DWORD bytes);

    ProxyRelayUdpAssoc *assocOf(const QByteArray &clientAddress, const ProxyRedirect &redirect);

private:
    QHash<QByteArray, ProxyRelayUdpAssoc *> m_assocs;

    RecvOp m_recvOps[recvOpsCount];
};

#endif // PROXYRELAYUDPLISTENER_H
