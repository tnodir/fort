#include "confnamescache.h"

#include <sqlite/dbquery.h>

#include <fortglobal.h>

#include "confmanager.h"

ConfNamesCache::ConfNamesCache(const char *sqlSelectNameById, QObject *parent) :
    ConfManagerBase(parent), m_sqlSelectNameById(sqlSelectNameById)
{
}

void ConfNamesCache::setUp()
{
    connect(Fort::dependency<ConfManager>(), &ConfManager::imported, this, &ConfNamesCache::clear);
}

QString ConfNamesCache::nameById(quint8 id)
{
    if (id == 0)
        return {};

    const auto it = m_names.constFind(id);
    if (it != m_names.constEnd()) {
        return it.value();
    }

    const QString name =
            DbQuery(sqliteDb()).sql(m_sqlSelectNameById).vars({ id }).execute().toString();

    m_names.insert(id, name);

    return name;
}
