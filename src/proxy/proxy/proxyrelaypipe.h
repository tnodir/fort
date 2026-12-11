#ifndef PROXYRELAYPIPE_H
#define PROXYRELAYPIPE_H

#include "proxyrelayio.h"

// One direction of a relayed connection: waits for data by a zero-length receive, so has no buffer
// while idle; then receives into the loop's relay buffer and sends at once, both non-blocking. The
// unsent rest is copied into an own buffer, sent by an overlapped send and freed before receiving
// again. A held pipe receives up to heldBufferSize and keeps a copy, but sends nothing till
// released.
class ProxyRelayPipe
{
public:
    static constexpr int defaultHeldBufferSize = 64 * 1024;

    explicit ProxyRelayPipe(ProxyRelayIo *io, qint8 recvOpType, qint8 sendOpType,
            int heldBufferSize = defaultHeldBufferSize);

    bool isEof() const { return m_eof; }

    // The end of data is sent
    bool isFinished() const { return m_shutdown; }

    const char *data() const { return m_buffer.constData() + m_sent; }
    int dataSize() const { return m_buffer.size() - m_sent; }
    void skip(int size) { m_sent += size; }

    // Of non-blocking sockets
    void setFrom(SOCKET socket) { m_from = socket; }
    void setTo(SOCKET socket) { m_to = socket; }

    bool release();

    // Posts the next operation, if none is pending
    bool pump();

    void recvCompleted();
    void sendCompleted(DWORD bytes);

private:
    bool postRecv();
    bool postSend();

    void recvHeld();
    void recvRelayed();

    // Copies the received data, which waits for its send
    void keepData(const char *data, int size);

    // Of recv()'s result: false, when there is no data
    bool checkReceived(int n);

    void shutdownTo();

private:
    bool m_busy = false;
    bool m_held = true;
    bool m_eof = false;
    bool m_shutdown = false;
    bool m_error = false;

    int m_sent = 0;
    int m_heldBufferSize = 0;

    SOCKET m_from = INVALID_SOCKET;
    SOCKET m_to = INVALID_SOCKET;

    ProxyRelayIo *m_io = nullptr;

    ProxyRelayOp m_recvOp;
    ProxyRelayOp m_sendOp;

    QByteArray m_buffer;
};

#endif // PROXYRELAYPIPE_H
