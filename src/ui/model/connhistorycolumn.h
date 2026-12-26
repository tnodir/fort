#ifndef CONNHISTORYCOLUMN_H
#define CONNHISTORYCOLUMN_H

#include <QtGlobal>

enum class ConnHistoryColumn : qint8 {
    Program = 0,
    FileName,
    FilePath,
    ProcessId,
    Protocol,
    LocalIp,
    LocalPort,
    RemoteHostName,
    RemoteIp,
    RemotePort,
    Country,
    Direction,
    Reason,
    Download,
    Upload,
    Sum,
    Duration,
    Time,
    Count,
};

#endif // CONNHISTORYCOLUMN_H
