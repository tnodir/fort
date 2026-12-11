#include "proxyrelaypipe.h"

#include "proxyrelayloop.h"

ProxyRelayPipe::ProxyRelayPipe(ProxyRelayIo *io, qint8 recvOpType, qint8 sendOpType) : m_io(io)
{
    m_recvOp.type = recvOpType;
    m_sendOp.type = sendOpType;
}

bool ProxyRelayPipe::release()
{
    m_held = false;

    return pump();
}

bool ProxyRelayPipe::pump()
{
    if (m_busy)
        return true;

    if (m_error)
        return false;

    if (m_sent < m_size) {
        return m_held || postSend();
    }

    if (m_eof) {
        if (!m_held) {
            shutdownTo();
        }
        return true;
    }

    m_size = m_sent = 0;

    return postRecv();
}

void ProxyRelayPipe::recvCompleted()
{
    m_busy = false;

    if (m_held) {
        recvHeld();
    } else {
        recvRelayed();
    }
}

void ProxyRelayPipe::sendCompleted(DWORD bytes)
{
    m_busy = false;

    m_sent += int(bytes);
}

bool ProxyRelayPipe::postRecv()
{
    m_busy = true;

    return m_io->postRecv(m_from, m_recvOp, m_buffer, sizeof(m_buffer));
}

bool ProxyRelayPipe::postSend()
{
    m_busy = true;

    return m_io->postSend(m_to, m_sendOp, data(), dataSize());
}

void ProxyRelayPipe::recvHeld()
{
    ProxyRelayLoop *loop = m_io->loop();

    const int n = loop->recvRelay(m_from, m_heldBufferSize);
    if (!checkReceived(n))
        return;

    keepData(loop->relayData(), n);
}

void ProxyRelayPipe::recvRelayed()
{
    ProxyRelayLoop *loop = m_io->loop();

    const int n = loop->recvRelay(m_from);
    if (!checkReceived(n))
        return;

    const char *data = loop->relayData();

    int sent = send(m_to, data, n, 0);
    if (sent == SOCKET_ERROR) {
        if (WSAGetLastError() != WSAEWOULDBLOCK) {
            m_error = true;
            return;
        }
        sent = 0;
    }

    if (sent < n) {
        keepData(data + sent, n - sent);
    }
}

void ProxyRelayPipe::keepData(const char *data, int size)
{
    if (m_buffer.size() < size) {
        m_buffer.resize(size);
    }

    memcpy(m_buffer.data(), data, size);
    m_size = size;
}

bool ProxyRelayPipe::checkReceived(int n)
{
    if (n > 0)
        return true;

    if (n == 0) {
        m_eof = true;
    } else if (WSAGetLastError() != WSAEWOULDBLOCK) {
        m_error = true;
    }

    return false;
}

void ProxyRelayPipe::shutdownTo()
{
    if (m_shutdown)
        return;

    m_shutdown = true;

    shutdown(m_to, SD_SEND);
}
