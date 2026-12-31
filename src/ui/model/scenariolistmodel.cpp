#include "scenariolistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <util/iconcache.h>

#include "proxylistmodel.h"

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Name",
    "BlockTraffic",
    "FilterMode",
    "DefaultProxy",
    "Groups",
    "ModTime",
};
static_assert(std::size(columnIds) == int(ScenarioListColumn::Count));

}

ScenarioListModel::ScenarioListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *ScenarioListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void ScenarioListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confGroupManager = Fort::dependency<ConfGroupManager>();
    auto confProxyManager = Fort::dependency<ConfProxyManager>();
    auto confScenarioManager = Fort::dependency<ConfScenarioManager>();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confScenarioManager, &ConfScenarioManager::scenarioAdded, this, &TableItemModel::reset);
    connect(confScenarioManager, &ConfScenarioManager::scenarioRemoved, this,
            &TableItemModel::reset);
    connect(confScenarioManager, &ConfScenarioManager::scenarioUpdated, this,
            &TableItemModel::refresh);

    // The active Scenario, switched too, has the current settings' values
    connect(confManager, &ConfManager::confChanged, this, &TableItemModel::refresh);

    // The Groups' names are shown, the added and deleted ones are changed in all Scenarios
    connect(confGroupManager, &ConfGroupManager::groupAdded, this, &TableItemModel::refresh);
    connect(confGroupManager, &ConfGroupManager::groupRemoved, this, &TableItemModel::refresh);
    connect(confGroupManager, &ConfGroupManager::groupUpdated, this, &TableItemModel::refresh);

    // The Proxies' names are shown, the deleted Proxy is cleared from the Scenarios
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this, &TableItemModel::refresh);
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, this, &TableItemModel::refresh);
    connect(confProxyManager, &ConfProxyManager::proxyRenamed, this, &TableItemModel::refresh);
}

int ScenarioListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ScenarioListColumn::Count);
}

QVariant ScenarioListModel::headerData(int section, Qt::Orientation orientation, int role) const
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

QVariant ScenarioListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || scenarioRowAt(index.row()).isNull())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
        return dataDisplay(index);
    case Qt::ToolTipRole:
        return dataToolTip(index);

    // Icon
    case Qt::DecorationRole:
        return dataDecoration(index);
    }

    return {};
}

QVariant ScenarioListModel::headerDataDisplay(int section, int role) const
{
    const auto column = ScenarioListColumn(section);

    if (role == Qt::DisplayRole && column == ScenarioListColumn::Groups)
        return {};

    return columnName(column);
}

QVariant ScenarioListModel::headerDataDecoration(int section) const
{
    if (ScenarioListColumn(section) == ScenarioListColumn::Groups) {
        return IconCache::icon(":/icons/application_double.png");
    }

    return {};
}

QVariant ScenarioListModel::dataDisplay(const QModelIndex &index) const
{
    const auto &scenarioRow = scenarioRowAt(index.row());

    switch (ScenarioListColumn(index.column())) {
    case ScenarioListColumn::Name:
        return QString("%1) %2").arg(
                QString::number(scenarioRow.scenarioId), scenarioRow.displayName());
    case ScenarioListColumn::BlockTraffic:
        return FirewallConf::blockTrafficNames().value(scenarioRow.blockTrafficIndex);
    case ScenarioListColumn::FilterMode:
        return FirewallConf::filterModeNames().value(scenarioRow.filterMode);
    case ScenarioListColumn::DefaultProxy:
        return defaultProxyText(scenarioRow);
    case ScenarioListColumn::ModTime:
        return scenarioRow.modTime;
    default:
        return {};
    }
}

QVariant ScenarioListModel::dataToolTip(const QModelIndex &index) const
{
    if (ScenarioListColumn(index.column()) == ScenarioListColumn::Groups) {
        const auto &scenarioRow = scenarioRowAt(index.row());

        return confGroupManager()->groupNamesByMask(scenarioRow.groupsOnMask).join('\n');
    }

    if (isActiveScenario(index)) {
        return dataDisplay(index).toString() + '\n' + tr("Active Scenario");
    }

    return dataDisplay(index);
}

QVariant ScenarioListModel::dataDecoration(const QModelIndex &index) const
{
    const auto &scenarioRow = scenarioRowAt(index.row());

    switch (ScenarioListColumn(index.column())) {
    case ScenarioListColumn::Name:
        return isActiveScenario(index) ? IconCache::icon(":/icons/tick.png") : QVariant();
    case ScenarioListColumn::BlockTraffic:
        return IconCache::icon(
                FirewallConf::blockTrafficIconPaths().value(scenarioRow.blockTrafficIndex));
    case ScenarioListColumn::FilterMode:
        return IconCache::icon(FirewallConf::filterModeIconPaths().value(scenarioRow.filterMode));
    case ScenarioListColumn::Groups:
        return (scenarioRow.groupsOnMask != 0) ? IconCache::icon(":/icons/application_double.png")
                                               : QVariant();
    default:
        return {};
    }
}

QString ScenarioListModel::defaultProxyText(const ScenarioRow &scenarioRow)
{
    const quint8 proxyId = scenarioRow.defaultProxy.proxyId;
    const QString proxyName = ProxyListModel::defaultProxyName(proxyId);

    if (proxyId == 0 || scenarioRow.proxyEnabled)
        return proxyName;

    return tr("%1 (Proxy disabled)").arg(proxyName);
}

bool ScenarioListModel::isActiveScenario(const QModelIndex &index) const
{
    if (ScenarioListColumn(index.column()) != ScenarioListColumn::Name)
        return false;

    return scenarioRowAt(index.row()).scenarioId == Fort::conf().scenarioId();
}

const ScenarioRow &ScenarioListModel::scenarioRowAt(int row) const
{
    updateRowCache(row);

    return m_scenarioRow;
}

QString ScenarioListModel::activeScenarioName() const
{
    Scenario scenario;
    if (rowCount() <= 1
            || !confScenarioManager()->loadScenarioById(scenario, Fort::conf().scenarioId()))
        return {};

    return scenario.displayName();
}

QString ScenarioListModel::columnName(const ScenarioListColumn column)
{
    const QStringList columnNames = {
        tr("Scenario"),
        tr("Block Traffic"),
        tr("Filter Mode"),
        tr("Default Proxy"),
        tr("Groups"),
        tr("Change Time"),
    };

    return columnNames.value(int(column));
}

bool ScenarioListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    const int scenarioId = DbQuery(sqliteDb()).sql(sql()).vars(vars).execute().toInt();

    if (!confScenarioManager()->loadScenarioById(m_scenarioRow, scenarioId))
        return false;

    const FirewallConf conf(m_scenarioRow.flags);

    m_scenarioRow.proxyEnabled = conf.proxyEnabled();
    m_scenarioRow.blockTrafficIndex = conf.blockTrafficIndex();
    m_scenarioRow.filterMode = conf.filterMode();

    return true;
}

// The other fields are by ConfScenarioManager: the active Scenario's ones in its row are stale
QString ScenarioListModel::sqlBase() const
{
    return "SELECT scenario_id FROM scenario";
}
