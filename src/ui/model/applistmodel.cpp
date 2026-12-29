#include "applistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confspeedlimitmanager.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/net/netutil.h>

#include "applistmodeldata.h"
#include "applistmodelheaderdata.h"

using namespace Fort;

namespace {

QString sqlText(QString text)
{
    return '\'' + text.replace('\'', "''") + '\'';
}

// Not by LIKE: the paths have its "%" and "_"
QString sqlPathStartsWith(const QString &prefix)
{
    const QString prefixText = sqlText(prefix);

    return "substr(t.path, 1, length(" + prefixText + ")) = " + prefixText;
}

QString makeSqlSystemApp()
{
    const QStringList list = {
        "t.path = " + sqlText(FileUtil::systemApp()),
        sqlPathStartsWith(FileUtil::svcHostPrefix()),
        sqlPathStartsWith(FileUtil::normalizePath(FileUtil::systemWindowsPath()) + '\\'),
        // The environment variables are stored not expanded
        sqlPathStartsWith(R"(%systemroot%\)"),
        sqlPathStartsWith(R"(%windir%\)"),
    };

    // The path is NULL, if the first line of a wildcard program is empty
    return "coalesce(" + list.join(" OR ") + ", 0)";
}

}

AppListModel::AppListModel(QObject *parent) : FtsTableSqlModel(parent) { }

void AppListModel::setSortState(SortState v)
{
    if (m_sortState == v)
        return;

    m_sortState = v;
    emit sortStateChanged();

    resetLater();
}

void AppListModel::setFilters(FilterFlags v)
{
    if (m_filters == v)
        return;

    m_filters = v;
    emit filtersChanged();

    resetLater();
}

void AppListModel::setFilter(FilterFlag v, bool on)
{
    auto filters = m_filters;
    filters.setFlag(v, on);

    setFilters(filters);
}

void AppListModel::setFilterValue(FilterFlag v, Qt::CheckState checkState)
{
    m_filterValues.setFlag(v, (checkState == Qt::Checked));

    if (v == FilterObsolete) {
        updateObsoleteAppIds(checkState != Qt::PartiallyChecked);
    }

    setFilter(v, (checkState != Qt::PartiallyChecked));

    resetLater();
}

void AppListModel::setGroupFilter(const GroupFilter &v)
{
    if (m_groupFilter == v)
        return;

    m_groupFilter = v;
    emit filtersChanged();

    resetLater();
}

void AppListModel::clearFilters()
{
    m_filterValues = FilterNone;
    m_obsoleteAppIds.clear();

    setGroupFilter({});
    setFilters(FilterNone);
}

SqliteDb *AppListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void AppListModel::initialize()
{
    setSortColumn(int(AppListColumn::CreationTime));
    setSortOrder(Qt::DescendingOrder);

    connect(confManager(), &ConfManager::confChanged, this, &AppListModel::refresh);

    connect(confAppManager(), &ConfAppManager::appsChanged, this, &TableItemModel::reset);
    connect(confAppManager(), &ConfAppManager::appUpdated, this, &TableItemModel::refresh);

    connect(confGroupManager(), &ConfGroupManager::groupRemoved, this, &TableItemModel::reset);
    connect(confGroupManager(), &ConfGroupManager::groupUpdated, this, &TableItemModel::refresh);

    connect(confSpeedLimitManager(), &ConfSpeedLimitManager::speedLimitRemoved, this,
            &TableItemModel::reset);
    connect(confSpeedLimitManager(), &ConfSpeedLimitManager::speedLimitUpdated, this,
            &TableItemModel::refresh);

    connect(confProxyManager(), &ConfProxyManager::proxyRemoved, this, &TableItemModel::reset);

    connect(confBindManager(), &ConfBindManager::bindRemoved, this, &TableItemModel::reset);

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &AppListModel::refresh);
}

int AppListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(AppListColumn::Count);
}

QVariant AppListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal) {
        switch (role) {
        // Label
        case Qt::DisplayRole:
        case Qt::ToolTipRole: {
            const AppListModelHeaderData data(section, role);

            return data.headerDataDisplay();
        }

        // Icon
        case Qt::DecorationRole: {
            const AppListModelHeaderData data(section, role);

            return data.headerDataDecoration();
        }
        }
    }
    return {};
}

QVariant AppListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(index, role);

    // Icon
    case Qt::DecorationRole:
        return dataDecoration(index);

    // Foreground
    case Qt::ForegroundRole:
        return dataForeground(index);

    // Font
    case Qt::FontRole:
        return dataFont(index);
    }

    return {};
}

QVariant AppListModel::dataDisplay(const QModelIndex &index, int role) const
{
    const AppListModelData data = appDataAt(index, role);

    return data.dataDisplayRow();
}

QVariant AppListModel::dataDecoration(const QModelIndex &index) const
{
    const AppListModelData data = appDataAt(index);

    return data.dataDecorationIcon();
}

QVariant AppListModel::dataForeground(const QModelIndex &index) const
{
    const AppListModelData data = appDataAt(index);

    return data.dataForeground();
}

QVariant AppListModel::dataFont(const QModelIndex &index) const
{
    const AppListModelData data = appDataAt(index);

    return data.dataFont();
}

AppListModelData AppListModel::appDataAt(const QModelIndex &index, int role) const
{
    const int row = index.row();

    const auto &appRow = appRowAt(row);

    return AppListModelData(appRow, index, role);
}

const AppRow &AppListModel::appRowAt(int row) const
{
    updateRowCache(row);

    return m_appRow;
}

AppStatesCount AppListModel::appStatesCount() const
{
    const auto sql = "SELECT"
                     "    SUM(CASE WHEN blocked = 0 AND ask = 0 THEN 1 ELSE 0 END)," // Allowed
                     "    SUM(CASE WHEN blocked = 1 THEN 1 ELSE 0 END)," // Blocked
                     "    SUM(CASE WHEN ask = 1 THEN 1 ELSE 0 END)," // Asked
                     "    SUM(CASE WHEN alerted = 1 THEN 1 ELSE 0 END)" // Alerted
                     "  FROM ("
            + sqlBase() + sqlWhere() + ");";

    QVariantHash vars;
    fillQueryVars(vars);

    const auto list = DbQuery(sqliteDb()).sql(sql).vars(vars).execute(4).toList();

    return {
        .allowed = list.value(0).toInt(),
        .blocked = list.value(1).toInt(),
        .asked = list.value(2).toInt(),
        .alerted = list.value(3).toInt(),
    };
}

bool AppListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql()).vars(vars).prepareRow(stmt)) {
        m_appRow.invalidate();
        return false;
    }

    m_appRow.appId = stmt.columnInt64(0);
    m_appRow.appOriginPath = stmt.columnText(1);
    m_appRow.appPath = stmt.columnText(2);
    m_appRow.iconPath = stmt.columnText(3);
    m_appRow.appName = stmt.columnText(4);
    m_appRow.notes = stmt.columnText(5);
    m_appRow.isWildcard = stmt.columnBool(6);
    m_appRow.applyParent = stmt.columnBool(7);
    m_appRow.applyChild = stmt.columnBool(8);
    m_appRow.applySpecChild = stmt.columnBool(9);
    m_appRow.killChild = stmt.columnBool(10);
    m_appRow.blockInbound = stmt.columnBool(11);
    m_appRow.blockOutbound = stmt.columnBool(12);
    m_appRow.blockInet = stmt.columnBool(13);
    m_appRow.blockLan = stmt.columnBool(14);
    m_appRow.parked = stmt.columnBool(15);
    m_appRow.logStat = stmt.columnBool(16);
    m_appRow.logAllowedConn = stmt.columnBool(17);
    m_appRow.logBlockedConn = stmt.columnBool(18);
    m_appRow.blocked = stmt.columnBool(19);
    m_appRow.ask = stmt.columnBool(20);
    m_appRow.killProcess = stmt.columnBool(21);
    m_appRow.groups = stmt.columnUInt(22);
    m_appRow.inLimitEnabled = stmt.columnBool(23);
    m_appRow.outLimitEnabled = stmt.columnBool(24);
    m_appRow.speedLimits.in_limit_id = stmt.columnUInt(25);
    m_appRow.speedLimits.out_limit_id = stmt.columnUInt(26);
    m_appRow.proxyId = stmt.columnUInt(27);
    m_appRow.bindId = stmt.columnUInt(28);
    m_appRow.zones.accept_mask = stmt.columnUInt(29);
    m_appRow.zones.reject_mask = stmt.columnUInt(30);
    m_appRow.filtersText = stmt.columnText(31);
    m_appRow.ruleSet = ConfUtil::parseRuleSetIds(stmt.columnText(32));
    m_appRow.scheduleAction = stmt.columnInt(33);
    m_appRow.scheduleTime = stmt.columnDateTime(34);
    m_appRow.creatTime = stmt.columnDateTime(35);
    m_appRow.alerted = stmt.columnBool(36);

    return true;
}

QString AppListModel::sqlBase() const
{
    return "SELECT"
           "    t.app_id,"
           "    t.origin_path,"
           "    t.path,"
           "    t.icon_path,"
           "    t.name,"
           "    t.notes,"
           "    t.is_wildcard,"
           "    t.apply_parent,"
           "    t.apply_child,"
           "    t.apply_spec_child,"
           "    t.kill_child,"
           "    t.block_inbound,"
           "    t.block_outbound,"
           "    t.block_inet,"
           "    t.block_lan,"
           "    t.parked,"
           "    t.log_stat,"
           "    t.log_allowed_conn,"
           "    t.log_blocked_conn,"
           "    t.blocked,"
           "    t.ask,"
           "    t.kill_process,"
           "    t.groups_mask,"
           "    t.in_limit_enabled,"
           "    t.out_limit_enabled,"
           "    t.in_limit_id,"
           "    t.out_limit_id,"
           "    t.proxy_id,"
           "    t.bind_id,"
           "    t.accept_zones,"
           "    t.reject_zones,"
           "    t.filters_text,"
           "    (SELECT group_concat(ar.rule_id ORDER BY ar.order_index)"
           "      FROM app_rule ar WHERE ar.app_id = t.app_id) AS rule_ids,"
           "    t.end_action,"
           "    t.end_time,"
           "    t.creat_time,"
           "    (a.app_id IS NOT NULL) as alerted"
           "  FROM app t"
           "    LEFT JOIN app_alert a ON a.app_id = t.app_id"
           "    LEFT JOIN rule r ON r.rule_id = (SELECT ar.rule_id FROM app_rule ar"
           "      WHERE ar.app_id = t.app_id ORDER BY ar.order_index LIMIT 1)";
}

QString AppListModel::sqlWhere() const
{
    QString sql = FtsTableSqlModel::sqlWhere();

    static const QString sqlSystemApp = makeSqlSystemApp();

    QStringList list;

    if (filters() != FilterNone) {
        addSqlFilter(list, "alerted", FilterAlerted);
        addSqlFilter(list, "t.is_wildcard", FilterWildcard);
        addSqlFilter(list, "t.parked", FilterParked);
        addSqlFilter(list, "t.ask", FilterAsk);
        addSqlFilter(list, "t.kill_process", FilterKillProcess);
        addSqlObsoleteFilter(list);
        addSqlFilter(list, sqlSystemApp, FilterSystem);
    }

    addSqlGroupFilter(list);

    if (!list.isEmpty()) {
        sql += QLatin1String(sql.isEmpty() ? " WHERE " : " AND ") + list.join(" AND ");
    }

    return sql;
}

QString AppListModel::sqlWhereRegexp() const
{
    return " WHERE " + regexpFilterColumns();
}

QString AppListModel::sqlWhereFts() const
{
    return " WHERE t.app_id IN ( SELECT rowid FROM app_fts(:match) )";
}

QString AppListModel::sqlOrderColumn() const
{
    static const QString nameColumn = "lower(t.name)";
    static const QString pathColumn = "t.path";

    static const QStringList sortStateColumns = {
        "t.blocked ASC", // SortAllowed
        "t.blocked DESC", // SortBlocked
        "alerted DESC", // SortAlerted
        "t.ask DESC", // SortAsked
    };

    // %1 - the sort order
    static const QStringList orderColumns = {
        nameColumn + "%1", // Name
        "t.accept_zones%1, t.reject_zones%1", // Zones
        "t.filters_text%1, t.block_inbound%1, t.block_outbound%1, t.block_inet%1,"
        " t.block_lan%1", // Filters
        "r.rule_type ASC NULLS LAST, lower(r.name)%1", // Rule
        "t.groups_mask%1", // Groups
        "t.groups_mask%1", // Group
        "t.in_limit_id%1, t.out_limit_id%1", // Speed Limits
        "t.proxy_id%1", // Proxy
        "t.bind_id%1", // Interface
        "t.end_action%1, t.end_time%1", // Scheduled
        "t.blocked%1, t.ask%1", // Action
        pathColumn + "%1", // File Path
        "t.app_id%1", // Creation Time ~ App ID
        "t.notes%1", // Notes
    };

    static const QStringList postOrderColumns = {
        pathColumn, // Name
        nameColumn, // Zones
        nameColumn, // Filters
        nameColumn, // Rule
        nameColumn, // Groups
        nameColumn, // Group
        nameColumn, // Speed Limits
        nameColumn, // Proxy
        nameColumn, // Interface
        nameColumn, // Scheduled
        nameColumn, // Action
        nameColumn, // File Path
        nameColumn, // Creation Time ~ App ID
        nameColumn, // Notes
    };

    Q_ASSERT(sortColumn() >= 0 && sortColumn() < orderColumns.size()
            && orderColumns.size() == postOrderColumns.size());

    const auto sortStateStr =
            (sortState() != SortNone) ? sortStateColumns.at(sortState() - 1) + ", " : QString();

    const auto columnsStr = orderColumns.at(sortColumn()).arg(sqlOrderAsc());
    const auto &postColumnsStr = postOrderColumns.at(sortColumn());

    return sortStateStr + columnsStr + ", " + postColumnsStr;
}

const QStringList &AppListModel::regexpColumns() const
{
    static const QStringList g_regexpColumns = { "t.path", "t.name", "t.notes" };

    return g_regexpColumns;
}

void AppListModel::addSqlFilter(QStringList &list, const QString &name, FilterFlag flag) const
{
    if (filters().testFlag(flag)) {
        const QLatin1String value(filterValues().testFlag(flag) ? "1" : "0");

        list << QString("%1 = %2").arg(name, value);
    }
}

void AppListModel::addSqlObsoleteFilter(QStringList &list) const
{
    if (!filters().testFlag(FilterObsolete))
        return;

    addSqlFilter(list, "(t.app_id IN (" + m_obsoleteAppIds + "))", FilterObsolete);
}

// The same as GroupFilter::isMatched()
void AppListModel::addSqlGroupFilter(QStringList &list) const
{
    static const QString idMask = "((t.groups_mask << 1) | (t.groups_mask = 0))";

    if (m_groupFilter.includeMask != 0) {
        list << QString("(%1 & %2) <> 0").arg(idMask, QString::number(m_groupFilter.includeMask));
    }
    if (m_groupFilter.excludeMask != 0) {
        list << QString("(%1 & %2) = 0").arg(idMask, QString::number(m_groupFilter.excludeMask));
    }
}

void AppListModel::updateObsoleteAppIds(bool enabled)
{
    m_obsoleteAppIds.clear();

    if (!enabled)
        return;

    const auto appIdList = confAppManager()->collectObsoleteApps(/*withParked=*/true);

    QStringList list;
    list.reserve(appIdList.size());

    for (const qint64 appId : appIdList) {
        list << QString::number(appId);
    }

    m_obsoleteAppIds = list.join(',');
}

void AppListModel::refresh()
{
    const int oldRowCount = sqlRowCount();

    invalidateRowCache();

    // The changed programs may leave the filtered list or come back to it
    if (oldRowCount >= 0 && rowCount() != oldRowCount) {
        reset();
        return;
    }

    emitColumnsChanged(0, columnCount() - 1);
}

QString AppListModel::columnName(const AppListColumn column)
{
    static QStringList g_columnNames;
    static int g_language = -1;

    const int language = translationManager()->language();
    if (g_language != language) {
        g_language = language;

        g_columnNames = {
            tr("Name"),
            tr("Zones"),
            tr("Filters"),
            tr("Rule"),
            tr("Groups"),
            tr("Group"),
            tr("Speed Limits"),
            tr("Proxy"),
            tr("Interface"),
            tr("Scheduled"),
            tr("Action"),
            tr("File Path"),
            tr("Creation Time"),
            tr("Notes"),
        };
    }

    return g_columnNames.value(int(column));
}
