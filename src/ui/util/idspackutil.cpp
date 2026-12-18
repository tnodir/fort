#include "idspackutil.h"

#include <algorithm>

namespace {

void writeVarInt(QByteArray &data, qint64 v)
{
    quint64 z = (quint64(v) << 1) ^ quint64(v >> 63);

    while (z >= 0x80) {
        data.append(char(z | 0x80));
        z >>= 7;
    }

    data.append(char(z));
}

bool readVarInt(const QByteArray &data, int &pos, qint64 &v)
{
    quint64 z = 0;

    for (int shift = 0; shift < 64 && pos < data.size(); shift += 7) {
        const quint8 b = quint8(data.at(pos++));

        z |= quint64(b & 0x7F) << shift;

        if ((b & 0x80) == 0) {
            v = qint64(z >> 1) ^ -qint64(z & 1);
            return true;
        }
    }

    return false;
}

int runLength(const QVector<qint64> &ids, int index)
{
    int end = index + 1;
    while (end < ids.size() && ids[end] == ids[end - 1] + 1) {
        ++end;
    }

    return end - index;
}

bool appendId(QVector<qint64> &ids, qint64 delta, qint64 idMax)
{
    const qint64 prevId = ids.isEmpty() ? 0 : ids.constLast();

    if (delta > idMax - prevId)
        return false;

    ids.append(prevId + delta);

    return true;
}

bool appendRun(QVector<qint64> &ids, qint64 negCount, qint64 idMax)
{
    const qint64 id = ids.constLast(); // the run's first id

    if (negCount > -2 || negCount < id - idMax - 1)
        return false;

    const qint64 count = -negCount;

    for (qint64 i = 1; i < count; ++i) {
        ids.append(id + i);
    }

    return true;
}

bool appendValue(QVector<qint64> &ids, qint64 v, qint64 idMax, bool &isRunAllowed)
{
    const bool isRun = (v <= 0);

    if (isRun && !isRunAllowed)
        return false;

    isRunAllowed = !isRun;

    return isRun ? appendRun(ids, v, idMax) : appendId(ids, v, idMax);
}

}

QByteArray IdsPackUtil::packIds(QVector<qint64> ids)
{
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

    QByteArray data;
    qint64 prevId = 0;

    for (int i = 0; i < ids.size();) {
        const qint64 id = ids[i];
        const int count = runLength(ids, i);

        writeVarInt(data, id - prevId);

        if (count > 1) {
            writeVarInt(data, -qint64(count));
        }

        prevId = id + count - 1;
        i += count;
    }

    return data;
}

bool IdsPackUtil::unpackIds(const QByteArray &data, QVector<qint64> &ids, qint64 idMax)
{
    ids.clear();

    bool isRunAllowed = false;
    int pos = 0;

    while (pos < data.size()) {
        qint64 v = 0;

        if (!readVarInt(data, pos, v) || !appendValue(ids, v, idMax, isRunAllowed))
            return false;
    }

    return true;
}
