#ifndef CONNAPP_H
#define CONNAPP_H

#include <QString>

// The connections' program: by its id or path
struct ConnApp
{
    bool isNull() const { return confAppId == 0 && appPath.isEmpty(); }

    bool operator==(const ConnApp &o) const = default;

    qint64 confAppId = 0;
    QString appPath;
};

#endif // CONNAPP_H
