#ifndef IDSPACKUTIL_H
#define IDSPACKUTIL_H

#include <QByteArray>
#include <QVector>

/* The positive ids packed ascending as the varints (zigzag) of the deltas from the previous ones;
 * a run of the following ids is by its negative length after its first id */
class IdsPackUtil
{
public:
    static QByteArray packIds(QVector<qint64> ids);

    /* Returns false on invalid data or an id over the maximum */
    static bool unpackIds(const QByteArray &data, QVector<qint64> &ids, qint64 idMax);
};

#endif // IDSPACKUTIL_H
