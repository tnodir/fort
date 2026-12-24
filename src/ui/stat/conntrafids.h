#ifndef CONNTRAFIDS_H
#define CONNTRAFIDS_H

#include <QHash>
#include <QSet>
#include <QVariant>

#include <sqlite/sqlite_types.h>

// The ids of the history's programs and hosts, used in the current hour: the first use in the hour
// adds the row or updates its time. The hosts of a program are limited: a torrent has thousands of
// them an hour
class ConnTrafIds
{
public:
    static constexpr qint64 InvalidId = -1;
    static constexpr qint64 OtherHostId = 0; // the hosts over the limit

    static constexpr int MaxAppHostCount = 500; // an hour

    explicit ConnTrafIds(SqliteDb *sqliteDb);

    // Reads the hour's hosts, written before the service's restart
    bool setTrafHour(qint32 trafHour);

    // The ids of a rolled back transaction are invalid
    void clear();

    qint64 appId(const QString &path, quint32 confAppId);
    qint64 hostId(qint64 appId, const QString &name);

private:
    qint64 upsertId(const char *sql, const QVariantList &vars);

private:
    qint32 m_trafHour = 0;

    SqliteDb *m_sqliteDb = nullptr;

    QHash<QString, qint64> m_appIds; // path => app_id
    QHash<QString, qint64> m_hostIds; // name => host_id
    QHash<qint64, QSet<qint64>> m_appHostIds; // app_id => host_ids
};

#endif // CONNTRAFIDS_H
