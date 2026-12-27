#include "groupfilter.h"

bool GroupFilter::isMatched(quint32 groups) const
{
    const quint64 idMask = (quint64(groups) << 1) | (groups == 0 ? 1 : 0);

    if ((idMask & excludeMask) != 0)
        return false;

    // Nothing is included: all the not excluded ones
    return includeMask == 0 || (idMask & includeMask) != 0;
}
