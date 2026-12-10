#ifndef APPFILEPURGE_H
#define APPFILEPURGE_H

#include <QVector>

#include "app.h"

// The snapshot of a file under a Program's mask
struct AppFileRow
{
    bool missing = false; // the file is deleted

    qint64 appId = 0;

    QString path;

    AppFileSnapshot snapshot;
};

namespace AppFilePurge {

// The deleted files' rows to purge. The Program's highest version of the same publisher's file of
// the same name is kept, to notice a later start of an older one: at most maxKeptCount of the first
// rows, i.e. of the last changed ones.
QVector<AppFileRow> obsoleteRows(const QVector<AppFileRow> &rows, int maxKeptCount);

}

#endif // APPFILEPURGE_H
