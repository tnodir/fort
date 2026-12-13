#include "proxylistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <fortglobal.h>

using namespace Fort;

ProxyListModel::ProxyListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *ProxyListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void ProxyListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confProxyManager = Fort::dependency<ConfProxyManager>();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confProxyManager, &ConfProxyManager::proxyAdded, this, &TableItemModel::reset);
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this, &TableItemModel::reset);
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, this, &TableItemModel::refresh);
    connect(confProxyManager, &ConfProxyManager::proxyRenamed, this, &TableItemModel::refresh);
}

int ProxyListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ProxyListColumn::Count);
}

QVariant ProxyListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return columnName(ProxyListColumn(section));
    }

    return {};
}

QVariant ProxyListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(index);
    }

    return {};
}

QVariant ProxyListModel::dataDisplay(const QModelIndex &index) const
{
    const auto &proxyRow = proxyRowAt(index.row());
    if (proxyRow.isNull())
        return {};

    switch (ProxyListColumn(index.column())) {
    case ProxyListColumn::Name:
        return QString("%1) %2").arg(QString::number(proxyRow.proxyId), proxyRow.name);
    case ProxyListColumn::Type:
        return Proxy::typeNames().value(proxyRow.type);
    case ProxyListColumn::Address:
        return proxyRow.hostPort();
    case ProxyListColumn::ModTime:
        return proxyRow.modTime;
    default:
        return {};
    }
}

const ProxyRow &ProxyListModel::proxyRowAt(int row) const
{
    updateRowCache(row);

    return m_proxyRow;
}

void ProxyListModel::addProxyItems(
        const std::function<void(const QString &name, int proxyId)> &addItem) const
{
    const int proxiesCount = rowCount();
    for (int row = 0; row < proxiesCount; ++row) {
        const auto &proxyRow = proxyRowAt(row);

        addItem(proxyRow.name, proxyRow.proxyId);
    }
}

QString ProxyListModel::columnName(const ProxyListColumn column)
{
    const QStringList columnNames = {
        tr("Proxy"),
        tr("Type"),
        tr("Address"),
        tr("Change Time"),
    };

    return columnNames.value(int(column));
}

bool ProxyListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    return updateProxyRow(sql(), vars, m_proxyRow);
}

bool ProxyListModel::updateProxyRow(
        const QString &sql, const QVariantHash &vars, ProxyRow &proxyRow) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepareRow(stmt))
        return false;

    ConfProxyManager::fillProxy(proxyRow, stmt);

    return true;
}

QString ProxyListModel::sqlBase() const
{
    // The columns of ConfProxyManager::fillProxy()
    return "SELECT"
           "    proxy_id,"
           "    proxy_type,"
           "    proxy_locals,"
           "    name,"
           "    notes,"
           "    host,"
           "    port,"
           "    user_name,"
           "    mod_time"
           "  FROM proxy";
}
