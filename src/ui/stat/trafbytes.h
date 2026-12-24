#ifndef TRAFBYTES_H
#define TRAFBYTES_H

#include <QtGlobal>

struct TrafBytes
{
    bool isEmpty() const { return inBytes == 0 && outBytes == 0; }

    qint64 sum() const { return inBytes + outBytes; }

    TrafBytes &operator+=(const TrafBytes &o)
    {
        inBytes += o.inBytes;
        outBytes += o.outBytes;
        return *this;
    }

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
