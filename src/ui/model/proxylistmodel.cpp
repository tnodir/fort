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

    proxyRow.proxyId = stmt.columnInt(0);
    proxyRow.type = ProxyType(stmt.columnInt(1));
    proxyRow.proxyLocals = stmt.columnBool(2);
    proxyRow.remoteDns = stmt.columnBool(3);
    proxyRow.name = stmt.columnText(4);
    proxyRow.notes = stmt.columnText(5);
    proxyRow.host = stmt.columnText(6);
    proxyRow.port = stmt.columnUInt(7);
    proxyRow.userName = stmt.columnText(8);
    proxyRow.modTime = stmt.columnDateTime(9);

    return true;
}

QString ProxyListModel::sqlBase() const
{
    return "SELECT"
           "    proxy_id,"
           "    proxy_type,"
           "    proxy_locals,"
           "    remote_dns,"
           "    name,"
           "    notes,"
           "    host,"
           "    port,"
           "    user_name,"
           "    mod_time"
           "  FROM proxy";
}
