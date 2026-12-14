#ifndef HTTPCONNECTHANDSHAKE_H
#define HTTPCONNECTHANDSHAKE_H

#include "proxyhandshake.h"

// The HTTP proxy's CONNECT method, the Basic authentication
class HttpConnectHandshake : public ProxyHandshake
{
public:
    using ProxyHandshake::ProxyHandshake;

    bool isTargetFailed() const override;

    void start() override;

protected:
    int processReply() override;

private:
    QByteArray targetAuthority() const;

private:
    quint16 m_statusCode = 0;
};

#endif // HTTPCONNECTHANDSHAKE_H
