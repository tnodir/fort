#include "appnamecache.h"

#include <fortglobal.h>

#include "appinfocache.h"

using namespace Fort;

QString AppNameCache::appName(const QString &appPath)
{
    const auto it = m_names.constFind(appPath);
    if (it != m_names.constEnd()) {
        return it.value();
    }

    return *m_names.insert(appPath, appInfoCache()->appName(appPath));
}

bool AppNameCache::refresh()
{
    bool changed = false;

    for (auto it = m_names.begin(); it != m_names.end(); ++it) {
        const QString name = appInfoCache()->appName(it.key());

        if (it.value() != name) {
            it.value() = name;
            changed = true;
        }
    }

    return changed;
}
