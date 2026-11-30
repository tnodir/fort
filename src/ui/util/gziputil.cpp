#include "gziputil.h"

#include <QtZlib/zlib.h>

namespace {

inline constexpr int GzipWindowBits = 16 + MAX_WBITS; // 16: with the gzip header and trailer
inline constexpr qint64 OutChunkSize = 256 * 1024;

// Inflate into the output's next chunk, a byte over the maximum size at most
int inflateChunk(z_stream &zs, QByteArray &out, qint64 maxSize)
{
    const qint64 outSize = out.size();
    const qint64 chunkSize = qMin(OutChunkSize, maxSize + 1 - outSize);

    out.resize(outSize + chunkSize);

    zs.next_out = reinterpret_cast<Bytef *>(out.data() + outSize);
    zs.avail_out = uInt(chunkSize);

    const int res = inflate(&zs, Z_NO_FLUSH);

    out.resize(outSize + chunkSize - zs.avail_out);

    return res;
}

}

bool GzipUtil::isGzip(const QByteArray &data)
{
    return data.size() >= 2 && quint8(data[0]) == 0x1F && quint8(data[1]) == 0x8B;
}

bool GzipUtil::decompress(const QByteArray &data, QByteArray &out, qint64 maxSize)
{
    out.clear();

    z_stream zs {};
    if (inflateInit2(&zs, GzipWindowBits) != Z_OK)
        return false;

    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    zs.avail_in = uInt(data.size());

    int res;
    do {
        res = inflateChunk(zs, out, maxSize);
    } while (res == Z_OK && out.size() <= maxSize);

    inflateEnd(&zs);

    return res == Z_STREAM_END && out.size() <= maxSize;
}
