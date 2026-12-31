#include "appstatmodel.h"

#include <QIcon>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <fortmanager.h>
#include <manager/translationmanager.h>
#include <model/connlistmodel.h>
#include <stat/statmanager.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>

#include "applistmodeldata.h"
#include "traflistmodel.h"

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Program",
    "Download",
    "Upload",
};
static_assert(std::size(columnIds) == int(AppStatColumn::Count));

QString wildcardNameVar(int index)
{
    return ":name" + QString::number(index);
}

QIcon wildcardAppIcon(const AppStatWildcardApp &wildcardApp)
{
    App app;
    app.isWildcard = true;
    app.iconPath = wildcardApp.iconPath;

    return AppListModelData(app).appIcon();
}

}

AppStatModel::AppStatModel(QObject *parent) : FtsTableSqlModel(parent) { }

void AppStatModel::setUnit(TrafUnitType::TrafUnit v)
{
    if (m_unitType.unit() == v)
        return;

    m_unitType.setUnit(v);

    refreshLater();
}

void AppStatModel::setType(TrafUnitType::TrafType v)
{
    if (m_unitType.type() == v)
        return;

    m_unitType.setType(v);

    resetLater();
}

void AppStatModel::setTrafTime(qint32 v)
{
    if (m_trafTime == v)
        return;

    m_trafTime = v;

    resetLater();
}

void AppStatModel::setGroupByApps(bool v)
{
    if (m_groupByApps == v)
        return;

    m_groupByApps = v;

    updateWildcardApps();

    resetLater();
}

SqliteDb *AppStatModel::sqliteDb() const
{
    return statManager()->sqliteDb();
}

void AppStatModel::initialize()
{
    setSortColumn(int(AppStatColumn::Download));
    setSortOrder(Qt::DescendingOrder);

    connect(statManager(), &StatManager::trafficCleared, this, &AppStatModel::resetLater);
    connect(statManager(), &StatManager::appStatRemoved, this, &AppStatModel::resetLater);
    connect(statManager(), &StatManager::appCreated, this, &AppStatModel::resetLater);
    connect(statManager(), &StatManager::appUpdated, this, &AppStatModel::resetLater);

    connect(confAppManager(), &ConfAppManager::appsChanged, this, &AppStatModel::onAppsChanged);
    connect(confAppManager(), &ConfAppManager::appUpdated, this, &AppStatModel::onAppsChanged);

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &AppStatModel::refresh);
}

void AppStatModel::onAppsChanged()
{
    if (updateWildcardApps()) {
        resetLater();
    }
}

bool AppStatModel::updateWildcardApps()
{
    QHash<qint64, AppStatWildcardApp> wildcardApps;

    if (groupByApps()) {
        confAppManager()->walkApps([&](const App &app) {
            if (app.isWildcard) {
                wildcardApps.insert(app.appId, { .name = app.appName, .iconPath = app.iconPath });
            }
            return true;
        });
    }

    if (m_wildcardApps == wildcardApps)
        return false;

    m_wildcardApps = wildcardApps;

    return true;
}

int AppStatModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(AppStatColumn::Count);
}

QVariant AppStatModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return headerDataDisplay(section, role);

    // Icon
    case Qt::DecorationRole:
        return headerDataDecoration(section);

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant AppStatModel::headerDataDisplay(int section, int role) const
{
    if (role == Qt::DisplayRole) {
        if (section >= int(AppStatColumn::Download) && section <= int(AppStatColumn::Upload))
            return {};
    }

    return AppStatModel::columnName(AppStatColumn(section));
}

QVariant AppStatModel::headerDataDecoration(int section) const
{
    switch (AppStatColumn(section)) {
    case AppStatColumn::Download:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/true));
    case AppStatColumn::Upload:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/false));
    }

    return {};
}

QVariant AppStatModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(index);

    // Icon
    case Qt::DecorationRole:
        return dataDecoration(index);

    // Font
    case Qt::FontRole:
        return dataFont(index);
    }

    return {};
}

QVariant AppStatModel::dataDisplay(const QModelIndex &index) const
{
    updateRowCache(index.row());

    switch (AppStatColumn(index.column())) {
    case AppStatColumn::Program:
        return dataDisplayName(index);
    case AppStatColumn::Download:
        return m_unitType.formatTrafUnit(m_appStatRow.bytes.inBytes);
    case AppStatColumn::Upload:
        return m_unitType.formatTrafUnit(m_appStatRow.bytes.outBytes);
    }

    return {};
}

QVariant AppStatModel::dataDisplayName(const QModelIndex &index) const
{
    if (index.row() == 0) {
        return tr("All");
    }

    if (!m_appStatRow.appName.isEmpty()) {
        return m_appStatRow.appName;
    }

    return appInfoCache()->appName(m_appStatRow.appPath);
}

QVariant AppStatModel::dataDecoration(const QModelIndex &index) const
{
    if (AppStatColumn(index.column()) != AppStatColumn::Program)
        return {};

    const int row = index.row();
    if (row == 0) {
        return IconCache::icon(":/icons/computer-96.png");
    }

    updateRowCache(row);

    if (isWildcardRow()) {
        return wildcardAppIcon(m_wildcardApps.value(m_appStatRow.confAppId));
    }

    return appInfoCache()->appIcon(m_appStatRow.appPath);
}

QVariant AppStatModel::dataFont(const QModelIndex &index) const
{
    if (AppStatColumn(index.column()) != AppStatColumn::Program)
        return {};

    updateRowCache(index.row());

    // The Program stays without the files of its old versions
    if (isWildcardRow())
        return {};

    if (!appInfoCache()->appFileExists(m_appStatRow.appPath)) {
        return GuiUtil::fontStrikeOut();
    }

    return {};
}

const AppStatRow &AppStatModel::appStatRowAt(int row) const
{
    updateRowCache(row);

    return m_appStatRow;
}

StatApp AppStatModel::statAppAt(int row) const
{
    const auto &appStatRow = appStatRowAt(row);
    if (appStatRow.isNull())
        return {};

    return { .appId = appStatRow.appId, .confAppId = isWildcardRow() ? appStatRow.confAppId : 0 };
}

qint64 AppStatModel::groupAppId(qint64 appId) const
{
    return aggregateGroupAppId("min", appId);
}

qint64 AppStatModel::lastAppId(qint64 appId) const
{
    return aggregateGroupAppId("max", appId);
}

qint64 AppStatModel::aggregateGroupAppId(const QString &aggregateFunc, qint64 appId) const
{
    if (!hasAppGroups())
        return appId;

    const auto sql = QString("SELECT %1(app_id) FROM app WHERE conf_app_id = ("
                             "    SELECT conf_app_id FROM app"
                             "      WHERE app_id = :app_id AND conf_app_id IN (%2));")
                             .arg(aggregateFunc, sqlWildcardAppIds());

    const QVariantHash vars = { { ":app_id", appId } };

    const qint64 groupedAppId = DbQuery(sqliteDb()).sql(sql).vars(vars).execute().toLongLong();

    return (groupedAppId != 0) ? groupedAppId : appId;
}

void AppStatModel::invalidateRowCache() const
{
    // Not by the rows' reads: the flush may change their order
    statManager()->flushTraffic();

    FtsTableSqlModel::invalidateRowCache();
}

void AppStatModel::fillQueryVars(QVariantHash &vars) const
{
    FtsTableSqlModel::fillQueryVars(vars);

    if (!hasAppGroups())
        return;

    int index = 0;
    for (const AppStatWildcardApp &wildcardApp : m_wildcardApps) {
        vars.insert(wildcardNameVar(index++), DbVar::nullable(wildcardApp.name));
    }
}

bool AppStatModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql()).vars(vars).prepareRow(stmt)) {
        m_appStatRow.invalidate();
        return false;
    }

    m_appStatRow.appId = stmt.columnInt64(0);
    m_appStatRow.confAppId = stmt.columnInt64(1);
    m_appStatRow.appPath = stmt.columnText(2);
    m_appStatRow.appName = stmt.columnText(3);
    m_appStatRow.bytes = { stmt.columnInt64(4), stmt.columnInt64(5) };

    return true;
}

QString AppStatModel::sqlBase() const
{
    const QString trafTotalTable = (type() == TrafUnitType::TrafTotal)
            ? "(SELECT sum(in_bytes) AS in_bytes, sum(out_bytes) AS out_bytes FROM traffic_app)"
            : trafTable("traffic");

    const auto sqlTotalTraf = QString("SELECT t.app_id, t.conf_app_id, '' AS path, '' AS name,"
                                      "    ta.in_bytes, ta.out_bytes"
                                      "  FROM (SELECT 0 AS app_id, 0 AS conf_app_id) t"
                                      "  LEFT JOIN %1 ta ON %2")
                                      .arg(trafTotalTable, sqlTrafTime());

    return sqlTotalTraf + " UNION ALL SELECT * FROM ("
            + (hasAppGroups() ? sqlAppGroupTraf() : sqlAppTraf());
}

QString AppStatModel::sqlAppTraf() const
{
    return QString("  SELECT t.app_id, t.conf_app_id, t.path, t.name, ta.in_bytes, ta.out_bytes"
                   "    FROM app t"
                   "    LEFT JOIN %1 ta ON ta.app_id = t.app_id AND %2")
            .arg(trafTable("traffic_app"), sqlTrafTime());
}

QString AppStatModel::sqlAppGroupTraf() const
{
    return QString("  SELECT t.app_id, t.conf_app_id, t.path, t.name, t.in_bytes, t.out_bytes"
                   "    FROM ("
                   "      SELECT *, NULL AS wildcard_app_id FROM (%1"
                   "        WHERE t.conf_app_id IS NULL OR t.conf_app_id NOT IN (%2))"
                   "      UNION ALL %3"
                   "    ) t")
            .arg(sqlAppTraf(), sqlWildcardAppIds(), sqlAppGroups());
}

// The first app's id stays the group's one, when the next versions of the program are added
QString AppStatModel::sqlAppGroups() const
{
    return QString("SELECT g.app_id, g.conf_app_id,"
                   "    (SELECT path FROM app WHERE app_id = g.last_app_id) AS path,"
                   "    ifnull((SELECT column2 FROM (%1) WHERE column1 = g.conf_app_id),"
                   "        (SELECT name FROM app WHERE app_id = g.last_app_id)) AS name,"
                   "    g.in_bytes, g.out_bytes, g.conf_app_id AS wildcard_app_id"
                   "  FROM ("
                   "    SELECT min(t.app_id) AS app_id, max(t.app_id) AS last_app_id,"
                   "        t.conf_app_id,"
                   "        sum(ta.in_bytes) AS in_bytes, sum(ta.out_bytes) AS out_bytes"
                   "      FROM app t"
                   "      LEFT JOIN %2 ta ON ta.app_id = t.app_id AND %3"
                   "      WHERE t.conf_app_id IN (%4)"
                   "      GROUP BY t.conf_app_id"
                   "  ) g")
            .arg(sqlWildcardApps(), trafTable("traffic_app"), sqlTrafTime(), sqlWildcardAppIds());
}

QString AppStatModel::sqlWildcardApps() const
{
    QStringList list;

    for (auto it = m_wildcardApps.cbegin(); it != m_wildcardApps.cend(); ++it) {
        list << QString("(%1, %2)").arg(QString::number(it.key()), wildcardNameVar(list.size()));
    }

    return "VALUES " + list.join(',');
}

QString AppStatModel::sqlWildcardAppIds(const TextMatcher &nameMatcher) const
{
    QStringList list;

    for (auto it = m_wildcardApps.cbegin(); it != m_wildcardApps.cend(); ++it) {
        if (nameMatcher.isMatched(it->name)) {
            list << QString::number(it.key());
        }
    }

    return list.join(',');
}

QString AppStatModel::trafTable(const QString &prefix) const
{
    switch (type()) {
    case TrafUnitType::TrafHourly:
        return prefix + "_hour";
    case TrafUnitType::TrafDaily:
        return prefix + "_day";
    case TrafUnitType::TrafMonthly:
        return prefix + "_month";
    case TrafUnitType::TrafTotal:
        break;
    }

    return prefix;
}

QString AppStatModel::sqlTrafTime() const
{
    return (type() == TrafUnitType::TrafTotal) ? "1 = 1"
                                               : ("ta.traf_time = " + QString::number(m_trafTime));
}

QString AppStatModel::sqlEnd() const
{
    return ")";
}

QString AppStatModel::sqlWhereRegexp() const
{
    if (hasAppGroups()) {
        return sqlWhereAppGroup(regexpFilterColumns());
    }

    return " WHERE " + regexpFilterColumns();
}

QString AppStatModel::sqlWhereFts() const
{
    const QString sqlAppFilter = "app_id IN ( SELECT rowid FROM app_fts(:match) )";

    if (hasAppGroups()) {
        return sqlWhereAppGroup(sqlAppFilter);
    }

    return " WHERE t." + sqlAppFilter;
}

// The whole groups by any of their apps or by the Program's name
QString AppStatModel::sqlWhereAppGroup(const QString &sqlAppFilter) const
{
    TextMatcher nameMatcher;
    nameMatcher.setFilter(textFilter());

    // One subquery: it's run for each part of the UNION
    return QString(" WHERE (ifnull(t.wildcard_app_id, -t.app_id) IN ("
                   "    SELECT iif(conf_app_id IN (%1), conf_app_id, -app_id) FROM app WHERE %2)"
                   "  OR t.wildcard_app_id IN (%3))")
            .arg(sqlWildcardAppIds(), sqlAppFilter, sqlWildcardAppIds(nameMatcher));
}

QString AppStatModel::sqlOrderColumn() const
{
    static const QStringList orderColumns = {
        "lower(name)", // Program
        "in_bytes", // Download
        "out_bytes", // Upload
    };

    Q_ASSERT(sortColumn() >= 0 && sortColumn() < orderColumns.size());

    const auto &columnsStr = orderColumns.at(sortColumn());

    return columnsStr + sqlOrderAsc() + ", path";
}

const QStringList &AppStatModel::regexpColumns() const
{
    static const QStringList g_regexpColumns = { "path", "name" };

    return g_regexpColumns;
}

QString AppStatModel::columnName(const AppStatColumn column)
{
    static QStringList g_columnNames;
    static int g_language = -1;

    const int language = translationManager()->language();
    if (g_language != language) {
        g_language = language;

        g_columnNames = {
            tr("Program"),
            tr("Download"),
            tr("Upload"),
        };
    }

    return g_columnNames.value(int(column));
}
