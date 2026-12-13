#ifndef PROXYRELAYIO_H
#define PROXYRELAYIO_H

#include "proxyrelayutil.h"

class ProxyRelayIo;
class ProxyRelayLoop;

struct ProxyRelayOp : OVERLAPPED
{
    bool peek = false; // of a datagram socket, by postPeek()
    qint8 type = 0;

    ProxyRelayIo *io = nullptr;
};

// An object with overlapped operations on the relay's completion port
class ProxyRelayIo
{
public:
    explicit ProxyRelayIo(ProxyRelayLoop *loop);
    virtual ~ProxyRelayIo() = default;

    Q_DISABLE_COPY_MOVE(ProxyRelayIo)

    ProxyRelayLoop *loop() const { return m_loop; }

    bool isClosed() const { return m_closed; }

    // Closed and without pending operations: to be deleted
    bool isDone() const { return m_closed && m_pendingCount == 0; }

    void completeOp(ProxyRelayOp *op, DWORD bytes, int error);

    // A zero-length receive of a stream socket: completes on the data's arrival or the end
    bool postZeroRecv(SOCKET socket, ProxyRelayOp &op);
    // A zero-length receive of a datagram socket: completes on a datagram's arrival, leaving it
    // queued (without MSG_PEEK the datagram would be dequeued and lost); a non-empty datagram's
    // completion has ERROR_MORE_DATA, completed as a success
    bool postPeek(SOCKET socket, ProxyRelayOp &op);
    bool postSend(SOCKET socket, ProxyRelayOp &op, const char *data, int size);

    // Closes the sockets: their pending operations complete with an error
    virtual void close() = 0;

    // Of the relay's proxies: called by the loop
    virtual void proxiesChanged() { }

protected:
    void setClosed() { m_closed = true; }

    bool postRecvFlags(SOCKET socket, ProxyRelayOp &op, WSABUF buf, DWORD flags);

    void beginOp(ProxyRelayOp &op);
    bool checkPosted(bool ok);

    virtual void opCompleted(ProxyRelayOp *op, DWORD bytes, int error) = 0;

private:
    bool m_closed = false;

    int m_pendingCount = 0;

    ProxyRelayLoop *m_loop = nullptr;
};

#endif // PROXYRELAYIO_H
