#ifndef TRAFBYTES_H
#define TRAFBYTES_H

#include <QtGlobal>

struct TrafBytes
{
    qint64 inBytes = 0;
    qint64 outBytes = 0;
};

// The traffic of a period: of an hour, a day or a month
struct TrafTimeBytes
{
    qint32 trafTime = 0;
    TrafBytes bytes;
};

#endif // TRAFBYTES_H
