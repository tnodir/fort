#include "bindlistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <fortglobal.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Name",
    "Adapter",
    "Address",
    "ModTime",
};
static_assert(std::size(columnIds) == int(BindListColumn::Count));

}

BindListModel::BindListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *BindListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void BindListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confBindManager = Fort::dependency<ConfBindManager>();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confBindManager, &ConfBindManager::bindAdded, this, &TableItemModel::reset);
    connect(confBindManager, &ConfBindManager::bindRemoved, this, &TableItemModel::reset);
    connect(confBindManager, &ConfBindManager::bindUpdated, this, &TableItemModel::refresh);

    connect(confBindManager, &ConfBindManager::driverBindsChanged, this,
            &BindListModel::refreshAddresses);
}

int BindListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(BindListColumn::Count);
}

QVariant BindListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return columnName(BindListColumn(section));

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant BindListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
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

void BindListModel::refreshAddresses()
{
    emitColumnsChanged(int(BindListColumn::Adapter), int(BindListColumn::Address));
}

QVariant BindListModel::dataDisplay(const QModelIndex &index) const
{
    const auto &bindRow = bindRowAt(index.row());
    if (bindRow.isNull())
        return {};

    switch (BindListColumn(index.column())) {
    case BindListColumn::Name:
        return QString("%1) %2").arg(QString::number(bindRow.bindId), bindRow.name);
    case BindListColumn::Adapter:
        return adapterText(bindRow);
    case BindListColumn::Address: {
        const QString text = addressText(bindRow);
        return text.isEmpty() ? tr("No address") : text;
    }
    case BindListColumn::ModTime:
        return bindRow.modTime;
    default:
        return {};
    }
}

QVariant BindListModel::dataToolTip(const QModelIndex &index) const
{
    const auto &bindRow = bindRowAt(index.row());
    if (bindRow.isNull())
        return {};

    switch (BindListColumn(index.column())) {
    case BindListColumn::Adapter:
        return bindRow.adapterGuid;
    case BindListColumn::Address:
        if (addressText(bindRow).isEmpty()) {
            return tr("The interface isn't connected: its programs' connections are blocked");
        }
        break;
    default:
        break;
    }

    return dataDisplay(index);
}

QVariant BindListModel::dataDecoration(const QModelIndex &index) const
{
    if (BindListColumn(index.column()) != BindListColumn::Address)
        return {};

    const auto &bindRow = bindRowAt(index.row());
    if (bindRow.isNull() || !addressText(bindRow).isEmpty())
        return {};

    return IconCache::icon(":/icons/error.png");
}

const BindRow &BindListModel::bindRowAt(int row) const
{
    updateRowCache(row);

    return m_bindRow;
}

void BindListModel::addBindItems(
        const std::function<void(const QString &name, int bindId)> &addItem) const
{
    const int bindsCount = rowCount();
    for (int row = 0; row < bindsCount; ++row) {
        const auto &bindRow = bindRowAt(row);

        addItem(bindRow.name, bindRow.bindId);
    }
}

QString BindListModel::adapterText(const BindRow &bindRow)
{
    const NetAdapter adapter = confBindManager()->adapterByGuid(bindRow.adapterGuid);

    return adapter.isNull() ? tr("Not found") : adapter.name;
}

QString BindListModel::addressText(const BindRow &bindRow)
{
    const FORT_CONF_BINDS &binds = confBindManager()->driverBinds();
    const int index = bindRow.bindId - 1;

    QStringList list;

    if (binds.ip4[index] != 0) {
        list << NetFormatUtil::ip4ToText(binds.ip4[index]);
    }

    const ip6_addr_t &ip6 = binds.ip6[index];
    if (ip6.lo64 != 0 || ip6.hi64 != 0) {
        list << NetFormatUtil::ip6ToText(ip6);
    }

    return list.join(", ");
}

QString BindListModel::columnName(const BindListColumn column)
{
    const QStringList columnNames = {
        tr("Name"),
        tr("Network Interface"),
        tr("Address"),
        tr("Change Time"),
    };

    return columnNames.value(int(column));
}

bool BindListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    return updateBindRow(sql(), vars, m_bindRow);
}

bool BindListModel::updateBindRow(
        const QString &sql, const QVariantHash &vars, BindRow &bindRow) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepareRow(stmt))
        return false;

    ConfBindManager::fillBind(bindRow, stmt);

    return true;
}

QString BindListModel::sqlBase() const
{
    // The columns of ConfBindManager::fillBind()
    return "SELECT"
           "    bind_id,"
           "    bind_udp,"
           "    name,"
           "    adapter_guid,"
           "    mod_time"
           "  FROM bind";
}
