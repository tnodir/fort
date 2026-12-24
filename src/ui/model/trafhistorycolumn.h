#ifndef TRAFHISTORYCOLUMN_H
#define TRAFHISTORYCOLUMN_H

#include <QtGlobal>

enum class TrafHistoryColumn : qint8 {
    Program = 0,
    HostName,
    Port,
    Protocol,
    Direction,
    Download,
    Upload,
    Sum,
    Count,
};

#endif // TRAFHISTORYCOLUMN_H
