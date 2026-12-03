#ifndef PROXYRELAYPIPE_H
#define PROXYRELAYPIPE_H

#include "proxyrelayio.h"

// One direction of a relayed connection: receives into the buffer, sends it whole, then receives
// again. A held pipe receives once, but sends nothing till released.
class ProxyRelayPipe
{
public:
    explicit ProxyRelayPipe(ProxyRelayIo *io, qint8 recvOpType, qint8 sendOpType);

    bool isEof() const { return m_eof; }

    // The end of data is sent
    bool isFinished() const { return m_shutdown; }

    const char *data() const { return m_buffer + m_sent; }
    int dataSize() const { return m_size - m_sent; }
    void skip(int size) { m_sent += size; }

    void setFrom(SOCKET socket) { m_from = socket; }
    void setTo(SOCKET socket) { m_to = socket; }

    bool release();

    // Posts the next operation, if none is pending
    bool pump();

    void recvCompleted(DWORD bytes);
    void sendCompleted(DWORD bytes);

private:
    bool postRecv();
    bool postSend();

    void shutdownTo();

private:
    bool m_busy = false;
    bool m_held = true;
    bool m_eof = false;
    bool m_shutdown = false;

    int m_size = 0;
    int m_sent = 0;

    SOCKET m_from = INVALID_SOCKET;
    SOCKET m_to = INVALID_SOCKET;

    ProxyRelayIo *m_io = nullptr;

    ProxyRelayOp m_recvOp;
    ProxyRelayOp m_sendOp;

    char m_buffer[64 * 1024];
};

#endif // PROXYRELAYPIPE_H
