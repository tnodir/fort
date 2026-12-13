#ifndef HTTPCONNECTHANDSHAKE_H
#define HTTPCONNECTHANDSHAKE_H

#include "proxyhandshake.h"

// The HTTP proxy's CONNECT method, the Basic authentication
class HttpConnectHandshake : public ProxyHandshake
{
public:
    using ProxyHandshake::ProxyHandshake;

    void start() override;

protected:
    int processReply() override;

private:
    QByteArray targetAuthority() const;
};

#endif // HTTPCONNECTHANDSHAKE_H
