#ifndef GROUPFILTER_H
#define GROUPFILTER_H

#include <QtGlobal>

// The filter by a program's Groups: any of the included ones, none of the excluded ones.
// The masks' bits are the Groups' ids, the bit 0 is No Group: a program without Groups
struct GroupFilter
{
    bool isEmpty() const { return *this == GroupFilter(); }

    bool isMatched(quint32 groups) const;

    bool operator==(const GroupFilter &o) const = default;

    quint64 includeMask = 0;
    quint64 excludeMask = 0;
};

#endif // GROUPFILTER_H
