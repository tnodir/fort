#ifndef GZIPUTIL_H
#define GZIPUTIL_H

#include <QByteArray>

class GzipUtil
{
public:
    // By the signature, not by a file's extension
    static bool isGzip(const QByteArray &data);

    // Fails on a broken or truncated gzip data and on the decompressed data's size over the
    // maximum: the output is bigger than the maximum then
    static bool decompress(const QByteArray &data, QByteArray &out, qint64 maxSize);
};

#endif // GZIPUTIL_H
