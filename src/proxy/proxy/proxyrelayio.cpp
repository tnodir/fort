#include "proxyrelayio.h"

ProxyRelayIo::ProxyRelayIo(ProxyRelayLoop *loop) : m_loop(loop) { }

void ProxyRelayIo::completeOp(ProxyRelayOp *op, DWORD bytes, int error)
{
    --m_pendingCount;

    if (m_closed)
        return;

    // A datagram longer than the peek's zero length: the datagrams are received by peeks only
    if (op->peek && error == ERROR_MORE_DATA) {
        error = 0;
    }

    opCompleted(op, bytes, error);
}

bool ProxyRelayIo::postZeroRecv(SOCKET socket, ProxyRelayOp &op)
{
    return postRecvFlags(socket, op, {}, 0);
}

bool ProxyRelayIo::postPeek(SOCKET socket, ProxyRelayOp &op)
{
    op.peek = true;

    return postRecvFlags(socket, op, {}, MSG_PEEK);
}

bool ProxyRelayIo::postSend(SOCKET socket, ProxyRelayOp &op, const char *data, int size)
{
    WSABUF buf = { .len = ULONG(size), .buf = const_cast<char *>(data) };

    beginOp(op);

    return checkPosted(WSASend(socket, &buf, 1, nullptr, 0, &op, nullptr) == 0);
}

bool ProxyRelayIo::postRecvFlags(SOCKET socket, ProxyRelayOp &op, WSABUF buf, DWORD flags)
{
    beginOp(op);

    return checkPosted(WSARecv(socket, &buf, 1, nullptr, &flags, &op, nullptr) == 0);
}

void ProxyRelayIo::beginOp(ProxyRelayOp &op)
{
    static_cast<OVERLAPPED &>(op) = {};
    op.io = this;

    ++m_pendingCount;
}

bool ProxyRelayIo::checkPosted(bool ok)
{
    // A completion is queued on success too
    if (ok || WSAGetLastError() == WSA_IO_PENDING)
        return true;

    --m_pendingCount;

    return false;
}
