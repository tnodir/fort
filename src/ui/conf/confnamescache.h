#ifndef CONFNAMESCACHE_H
#define CONFNAMESCACHE_H

#include <QHash>

#include "confmanagerbase.h"

// The names of a conf table's rows by their ids: a missing row's empty name too, so the owner
// clears it by its rows' changes
class ConfNamesCache : public ConfManagerBase
{
public:
    explicit ConfNamesCache(const char *sqlSelectNameById, QObject *parent = nullptr);

    // Clears by the imported DB: it may reuse the ids
    void setUp();

    QString nameById(quint8 id);

    void clear() { m_names.clear(); }

private:
    const char *const m_sqlSelectNameById;

    QHash<quint8, QString> m_names;
};

#endif // CONFNAMESCACHE_H
