#include "bind.h"

bool Bind::isEqual(const Bind &o) const
{
    return bindUdp == o.bindUdp && name == o.name && adapterGuid == o.adapterGuid;
}

Bind::Field Bind::validate() const
{
    if (name.isEmpty())
        return FieldName;

    if (adapterGuid.isEmpty())
        return FieldAdapter;

    return FieldNone;
}
