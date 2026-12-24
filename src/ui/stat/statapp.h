#ifndef STATAPP_H
#define STATAPP_H

#include <QtGlobal>

// The statistics' app: of a path, or with the program's id of all its paths
struct StatApp
{
    bool isNull() const { return appId == 0; }

    bool operator==(const StatApp &o) const = default;

    qint64 appId = 0;
    qint64 confAppId = 0;
};

#endif // STATAPP_H
