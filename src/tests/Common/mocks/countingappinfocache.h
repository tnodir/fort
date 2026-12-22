#ifndef COUNTINGAPPINFOCACHE_H
#define COUNTINGAPPINFOCACHE_H

#include <QHash>

#include "mockappinfocache.h"

class CountingAppInfoCache : public MockAppInfoCache
{
public:
    QString appName(const QString &appPath) override
    {
        ++callCount;
        return names.value(appPath);
    }

    int callCount = 0;

    QHash<QString, QString> names;
};

#endif // COUNTINGAPPINFOCACHE_H
