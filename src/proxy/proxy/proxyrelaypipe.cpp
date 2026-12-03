#include "proxyrelaypipe.h"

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

void ProxyRelayPipe::recvCompleted(DWORD bytes)
{
    m_busy = false;

    if (bytes == 0) {
        m_eof = true;
    } else {
        m_size = int(bytes);
        m_sent = 0;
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

void ProxyRelayPipe::shutdownTo()
{
    if (m_shutdown)
        return;

    m_shutdown = true;

    shutdown(m_to, SD_SEND);
}
