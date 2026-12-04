#include "proxy.h"

bool Proxy::isOptionsEqual(const Proxy &o) const
{
    return proxyLocals == o.proxyLocals && remoteDns == o.remoteDns && type == o.type
            && port == o.port && notes == o.notes && host == o.host && userName == o.userName
            && password == o.password;
}

bool Proxy::isNameEqual(const Proxy &o) const
{
    return name == o.name;
}
