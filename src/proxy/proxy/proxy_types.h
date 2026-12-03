#ifndef PROXY_TYPES_H
#define PROXY_TYPES_H

#include <QtGlobal>

enum ProxyType : qint8 {
    ProxyTypeSocks5 = 0,
    ProxyTypeHttp,
};

#endif // PROXY_TYPES_H
