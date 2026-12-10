#ifndef APPLISTCOLUMN_H
#define APPLISTCOLUMN_H

enum class AppListColumn : qint8 {
    Name = 0,
    Zones,
    Filters,
    Rule,
    Groups,
    Group,
    SpeedLimits,
    Proxy,
    Bind,
    Scheduled,
    Action,
    FilePath,
    Publisher,
    CreationTime,
    Notes,
    Count,
};

#endif // APPLISTCOLUMN_H
