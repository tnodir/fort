#ifndef APPSTATMODEL_H
#define APPSTATMODEL_H

#include <QHash>

#include <sqlite/sqlite_types.h>

#include <stat/statapp.h>
#include <stat/trafbytes.h>
#include <util/model/ftstablesqlmodel.h>
#include <util/textmatcher.h>

#include "appstatcolumn.h"
#include "trafunittype.h"

struct AppStatRow : TableRow
{
    quint32 confAppId = 0;

    qint64 appId = 0;

    TrafBytes bytes;

    QString appPath;
    QString appName;
};

// The wildcard Program of a group's row
struct AppStatWildcardApp
{
    bool operator==(const AppStatWildcardApp &o) const = default;

    QString name;
    QString iconPath;
};

class AppStatModel : public FtsTableSqlModel
{
    Q_OBJECT

public:
    explicit AppStatModel(QObject *parent = nullptr);

    TrafUnitType::TrafUnit unit() const { return m_unitType.unit(); }
    void setUnit(TrafUnitType::TrafUnit v);

    TrafUnitType::TrafType type() const { return m_unitType.type(); }
    void setType(TrafUnitType::TrafType v);

    qint32 trafTime() const { return m_trafTime; }
    void setTrafTime(qint32 v);

    // The paths of a wildcard Program are one row
    bool groupByApps() const { return m_groupByApps; }
    void setGroupByApps(bool v);

    SqliteDb *sqliteDb() const override;

    void initialize();

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const AppStatRow &appStatRowAt(int row) const;
    StatApp statAppAt(int row) const;

    // The id of the group's row with the app, or the app's one out of the groups
    qint64 groupAppId(qint64 appId) const;
    // The id of the last app (of the shown path) of the group's row, or the same one
    qint64 lastAppId(qint64 appId) const;

    static QString columnName(const AppStatColumn column);

protected:
    void invalidateRowCache() const override;
    void fillQueryVars(QVariantHash &vars) const override;
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_appStatRow; }

    QString sqlBase() const override;
    QString sqlEnd() const override;
    QString sqlWhereRegexp() const override;
    QString sqlWhereFts() const override;
    QString sqlOrderColumn() const override;

    const QStringList &regexpColumns() const override;

private:
    QVariant headerDataDisplay(int section, int role) const;
    QVariant headerDataDecoration(int section) const;

    QVariant dataDisplay(const QModelIndex &index) const;
    QVariant dataDisplayName(const QModelIndex &index) const;
    QVariant dataDecoration(const QModelIndex &index) const;
    QVariant dataFont(const QModelIndex &index) const;

    void onAppsChanged();
    bool updateWildcardApps();

    bool hasAppGroups() const { return !m_wildcardApps.isEmpty(); }
    bool isWildcardRow() const { return m_wildcardApps.contains(m_appStatRow.confAppId); }

    qint64 aggregateGroupAppId(const QString &aggregateFunc, qint64 appId) const;

    QString sqlAppTraf() const;
    QString sqlAppGroupTraf() const;
    QString sqlAppGroups() const;
    QString sqlWildcardApps() const;
    QString sqlWildcardAppIds(const TextMatcher &nameMatcher = {}) const;
    QString trafTable(const QString &prefix) const;
    QString sqlTrafTime() const;
    QString sqlWhereAppGroup(const QString &sqlAppFilter) const;

private:
    bool m_groupByApps : 1 = false;

    TrafUnitType m_unitType;

    qint32 m_trafTime = -1;

    QHash<qint64, AppStatWildcardApp> m_wildcardApps; // by their ids, empty without the grouping

    mutable AppStatRow m_appStatRow;
};

#endif // APPSTATMODEL_H
