#ifndef CONNAPP_H
#define CONNAPP_H

#include <QString>

// The connections' program: by its id or path
struct ConnApp
{
    bool isNull() const { return confAppId == 0 && appPath.isEmpty(); }

    bool isSameApp(const ConnApp &o) const
    {
        return (confAppId != 0 && confAppId == o.confAppId)
                || (!appPath.isEmpty() && appPath == o.appPath);
    }

    bool operator==(const ConnApp &o) const = default;

    qint64 confAppId = 0;
    QString appPath;
};

#endif // CONNAPP_H
