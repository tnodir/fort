#include "appfilepurge.h"

#include <QHash>

#include <util/fileutil.h>

namespace {

// The same publisher's file of the same name; empty - not signed validly
QString publisherFileKey(const AppFileRow &row)
{
    const AppFileSnapshot &snapshot = row.snapshot;
    if (snapshot.signer.isEmpty())
        return {};

    const QStringList parts = { QString::number(row.appId), FileUtil::fileName(row.path),
        snapshot.signerRoot, snapshot.signer };

    return parts.join('\n');
}

// By a higher version, else by an existing file of the same one
bool isRowReplacedBy(const AppFileRow &row, const AppFileRow &newRow)
{
    if (row.snapshot.isDowngrade(newRow.snapshot))
        return true;

    return row.missing && !newRow.missing && !newRow.snapshot.isDowngrade(row.snapshot);
}

QHash<QString, int> highestVersionRows(const QVector<AppFileRow> &rows)
{
    QHash<QString, int> indexes;

    for (int i = 0; i < rows.size(); ++i) {
        const QString key = publisherFileKey(rows[i]);
        if (key.isEmpty())
            continue;

        const auto it = indexes.constFind(key);
        if (it == indexes.constEnd() || isRowReplacedBy(rows[it.value()], rows[i])) {
            indexes.insert(key, i);
        }
    }

    return indexes;
}

}

namespace AppFilePurge {

QVector<AppFileRow> obsoleteRows(const QVector<AppFileRow> &rows, int maxKeptCount)
{
    const QHash<QString, int> highestRows = highestVersionRows(rows);

    QVector<AppFileRow> purgedRows;
    int keptCount = 0;

    for (int i = 0; i < rows.size(); ++i) {
        const AppFileRow &row = rows[i];
        if (!row.missing)
            continue;

        const bool isHighest = highestRows.value(publisherFileKey(row), -1) == i;

        if (isHighest && keptCount < maxKeptCount) {
            ++keptCount;
        } else {
            purgedRows.append(row);
        }
    }

    return purgedRows;
}

}
