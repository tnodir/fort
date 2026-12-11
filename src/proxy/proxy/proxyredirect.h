#ifndef PROXYREDIRECT_H
#define PROXYREDIRECT_H

#include <QByteArray>

#include "proxyserver.h"

// The redirected connection's or datagram's data from the driver
struct ProxyRedirect
{
    quint8 proxyId = 0;

    quint32 processId = 0;

    ProxyTarget target;

    // The WFP redirect records to set on the proxy connection's socket
    QByteArray records;
};

#endif // PROXYREDIRECT_H
