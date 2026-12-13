#ifndef PROXY_TYPES_H
#define PROXY_TYPES_H

#include <QtGlobal>

enum ProxyType : qint8 {
    ProxyTypeSocks5 = 0,
    ProxyTypeHttp,
};

// SOCKS5 sends the user name, password and host name prefixed by a byte of their length
inline constexpr int socks5FieldMaxSize = 0xFF;

#endif // PROXY_TYPES_H
