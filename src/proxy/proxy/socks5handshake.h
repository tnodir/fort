#ifndef SOCKS5HANDSHAKE_H
#define SOCKS5HANDSHAKE_H

#include "proxyhandshake.h"

// RFC 1928, the user/password authentication by RFC 1929
class Socks5Handshake : public ProxyHandshake
{
public:
    using ProxyHandshake::ProxyHandshake;

    void start() override;

protected:
    int processReply() override;

private:
    bool checkFields();

    enum State : qint8 {
        StateMethod = 0,
        StateAuth,
        StateConnect,
    };

    int processMethodReply();
    int processAuthReply();
    int processConnectReply();

    void writeAuthRequest();
    void writeConnectRequest();

private:
    State m_state = StateMethod;
};

#endif // SOCKS5HANDSHAKE_H
