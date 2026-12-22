#ifndef APPNAMECACHE_H
#define APPNAMECACHE_H

#include <QHash>
#include <QString>

// The programs' names for a sorting: getting a name checks the program's file, and it must not
// change during the sorting
class AppNameCache
{
public:
    QString appName(const QString &appPath);

    /* Returns whether any of the cached names is changed */
    bool refresh();

    void clear() { m_names.clear(); }

private:
    QHash<QString, QString> m_names; // by app path
};

#endif // APPNAMECACHE_H
