#include "trafhistorymodel.h"

#include <QHash>
#include <QIcon>

#include <sqlite/sqlitestmt.h>

#include <stat/conntrafids.h>
#include <util/dateutil.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>

#include "traflistmodel.h"

namespace {

// The same columns of the Connections, ConnListColumn::Count: none
inline constexpr ConnListColumn connListColumns[] = {
    ConnListColumn::Program,
    ConnListColumn::RemoteHostName,
    ConnListColumn::RemotePort,
    ConnListColumn::Protocol,
    ConnListColumn::Direction,
    ConnListColumn::Count, // Download
    ConnListColumn::Count, // Upload
    ConnListColumn::Count, // Sum
};
static_assert(std::size(connListColumns) == int(TrafHistoryColumn::Count));

ConnListColumn connListColumn(TrafHistoryColumn column)
{
    return connListColumns[int(column)];
}

struct GroupSql
{
    const char *columns;
    const char *groupBy;
};

// By the TrafHistoryGroup
const GroupSql groupSqls[] = {
    { "t.app_id, 0 AS host_id, 0 AS port, 0 AS ip_proto, 0 AS inbound", "t.app_id" },
    { "0 AS app_id, t.host_id, 0 AS port, 0 AS ip_proto, 0 AS inbound", "t.host_id" },
    { "t.app_id, t.host_id, t.port, t.ip_proto, t.inbound",
            "t.app_id, t.host_id, t.port, t.ip_proto, t.inbound" },
};

}

TrafHistoryModel::TrafHistoryModel(QObject *parent) : HistoryModel(parent)
{
    setSortColumn(int(TrafHistoryColumn::Sum));
    setSortOrder(Qt::DescendingOrder);
}

void TrafHistoryModel::setGroup(TrafHistoryGroup v)
{
    if (m_group == v)
        return;

    m_group = v;

    if (!hasColumn(sortedColumn())) {
        setSortColumn(int(TrafHistoryColumn::Sum));
        setSortOrder(Qt::DescendingOrder);
    }

    reset();
}

bool TrafHistoryModel::hasColumn(TrafHistoryColumn column) const
{
    switch (column) {
    case TrafHistoryColumn::Program:
        return group() != TrafHistoryGroup::Hosts;
    case TrafHistoryColumn::HostName:
        return group() != TrafHistoryGroup::Programs;
    case TrafHistoryColumn::Port:
    case TrafHistoryColumn::Protocol:
    case TrafHistoryColumn::Direction:
        return group() == TrafHistoryGroup::Details;
    default:
        return true;
    }
}

int TrafHistoryModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(TrafHistoryColumn::Count);
}

QVariant TrafHistoryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    const auto column = TrafHistoryColumn(section);

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return headerDataDisplay(column, role);

    // Icon
    case Qt::DecorationRole:
        return headerDataDecoration(column);
    }

    return {};
}

QVariant TrafHistoryModel::headerDataDisplay(TrafHistoryColumn column, int role) const
{
    if (role == Qt::DisplayRole) {
        return (column == TrafHistoryColumn::Direction) ? QString() : columnName(column);
    }

    if (column == TrafHistoryColumn::Port) {
        return columnName(column) + '\n'
                + tr("Remote for outbound connections, local for inbound ones");
    }

    return columnName(column);
}

QVariant TrafHistoryModel::headerDataDecoration(TrafHistoryColumn column) const
{
    switch (column) {
    case TrafHistoryColumn::Download:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/true));
    case TrafHistoryColumn::Upload:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/false));
    default:
        return IconCache::icon(ConnListModel::columnIconPath(connListColumn(column)));
    }
}

QVariant TrafHistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const auto &trafRow = trafRowAt(index.row());
    const auto column = TrafHistoryColumn(index.column());

    if (trafRow.isNull() || !hasColumn(column))
        return {};

    switch (role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(trafRow, column, role);
    default:
        return ConnListModel::connData(trafRow, connListColumn(column), role);
    }
}

QVariant TrafHistoryModel::dataDisplay(
        const TrafHistoryRow &trafRow, TrafHistoryColumn column, int role) const
{
    switch (column) {
    case TrafHistoryColumn::HostName:
        return hostText(trafRow, role);
    case TrafHistoryColumn::Port:
        // The other hosts' ports aren't known
        return isOtherHost(trafRow)
                ? QVariant()
                : ConnListModel::connData(trafRow, connListColumn(column), role);
    case TrafHistoryColumn::Download:
        return unitType().formatTrafUnit(trafRow.bytes.inBytes);
    case TrafHistoryColumn::Upload:
        return unitType().formatTrafUnit(trafRow.bytes.outBytes);
    case TrafHistoryColumn::Sum:
        return unitType().formatTrafUnit(trafRow.bytes.sum());
    default:
        return ConnListModel::connData(trafRow, connListColumn(column), role);
    }
}

QString TrafHistoryModel::hostText(const TrafHistoryRow &trafRow, int role) const
{
    if (!isOtherHost(trafRow)) {
        return NetFormatUtil::hostToAddressText(trafRow.remoteHost);
    }

    if (role == Qt::ToolTipRole) {
        return tr("The hosts over the first %1 ones of a program in an hour")
                .arg(ConnTrafIds::MaxAppHostCount);
    }

    return tr("Other");
}

const TrafHistoryRow &TrafHistoryModel::trafRowAt(int row) const
{
    updateRowCache(row);

    return m_trafRow;
}

bool TrafHistoryModel::isOtherHost(const TrafHistoryRow &trafRow) const
{
    return hasColumn(TrafHistoryColumn::HostName) && trafRow.hostId == ConnTrafIds::OtherHostId;
}

bool TrafHistoryModel::updateTableRow(const QVariantHash & /*vars*/, int row) const
{
    if (row >= m_trafRows.size())
        return false;

    m_trafRow = m_trafRows[row];

    return true;
}

void TrafHistoryModel::appendRow(const SqliteStmt &stmt)
{
    TrafHistoryRow trafRow;
    trafRow.appId = stmt.columnInt64(0);
    trafRow.hostId = stmt.columnInt64(1);
    trafRow.remotePort = stmt.columnInt(2);
    trafRow.ipProto = stmt.columnInt(3);
    trafRow.inbound = stmt.columnBool(4);
    trafRow.bytes = { stmt.columnInt64(5), stmt.columnInt64(6) };
    trafRow.confAppId = stmt.columnInt64(7);
    trafRow.appPath = stmt.columnText(8);
    trafRow.remoteHost = stmt.columnText(9);

    m_trafRows.append(trafRow);
}

// The DB's ids may be of others after the history's clearing
qint64 TrafHistoryModel::rowIdAt(int row) const
{
    const auto &trafRow = m_trafRows[row];

    return qint64(qHashMulti(0, trafRow.appPath, trafRow.remoteHost, trafRow.remotePort,
            trafRow.ipProto, bool(trafRow.inbound)));
}

void TrafHistoryModel::fillConds(SqlConds &sqlConds) const
{
    const qint64 startTime = filter().startTime();
    if (startTime != 0) {
        sqlConds.add("t.traf_time >= :start_hour", ":start_hour", DateUtil::getUnixHour(startTime));
    }

    HistoryModel::fillConds(sqlConds);
}

void TrafHistoryModel::fillHostCond(SqlConds &sqlConds) const
{
    sqlConds.add("t.host_id = (SELECT host_id FROM host WHERE name = :host_name)", ":host_name",
            filter().hostName);
}

QString TrafHistoryModel::sqlTermHostCond(const SearchTerm &term, SqlConds & /*sqlConds*/) const
{
    return "t.host_id IN (SELECT host_id FROM host WHERE " + sqlTermNameCond("name", term) + ")";
}

// Counting the groups takes as long as reading them
QString TrafHistoryModel::sqlTotals() const
{
    return "SELECT -1, SUM(t.in_bytes), SUM(t.out_bytes) FROM traffic_host_hour t";
}

HistoryModel::AppText TrafHistoryModel::sortAppText() const
{
    return (TrafHistoryColumn(sortColumn()) == TrafHistoryColumn::Program) ? AppTextName
                                                                           : AppTextNone;
}

QString TrafHistoryModel::sqlBase() const
{
    const GroupSql &groupSql = groupSqls[int(group())];

    return QString("SELECT t.app_id, t.host_id, t.port, t.ip_proto, t.inbound,"
                   "    t.in_bytes, t.out_bytes, a.conf_app_id, a.path, h.name"
                   "  FROM ("
                   "    SELECT ")
            + groupSql.columns
            + ", SUM(t.in_bytes) AS in_bytes, SUM(t.out_bytes) AS out_bytes"
              "      FROM traffic_host_hour t"
            + sqlConds() + " GROUP BY " + groupSql.groupBy
            + "  ) t"
              "    LEFT JOIN app a ON a.app_id = t.app_id"
              "    LEFT JOIN host h ON h.host_id = t.host_id";
}

QString TrafHistoryModel::sqlEnd() const
{
    return " LIMIT " + QString::number(maxRowCount);
}

QString TrafHistoryModel::sqlOrderColumn() const
{
    static const QStringList orderColumns = {
        sqlAppOrder(), // Program
        "h.name IS NULL %1, LOWER(h.name)", // HostName
        "t.port", // Port
        "t.ip_proto", // Protocol
        "t.inbound", // Direction
        "t.in_bytes", // Download
        "t.out_bytes", // Upload
        "t.in_bytes + t.out_bytes", // Sum
    };

    Q_ASSERT(sortColumn() >= 0 && sortColumn() < orderColumns.size());

    const QString order = sqlOrderAsc();
    QString columns = orderColumns.at(sortColumn());

    // The equal ones by the most traffic
    return columns.replace(" %1", order) + order
            + ", t.in_bytes + t.out_bytes DESC, a.path, h.name, t.port, t.ip_proto, t.inbound";
}

QString TrafHistoryModel::columnName(TrafHistoryColumn column)
{
    switch (column) {
    case TrafHistoryColumn::Port:
        return tr("Port");
    case TrafHistoryColumn::Download:
        return TrafListModel::columnName(TrafListColumn::Download);
    case TrafHistoryColumn::Upload:
        return TrafListModel::columnName(TrafListColumn::Upload);
    case TrafHistoryColumn::Sum:
        return TrafListModel::columnName(TrafListColumn::Sum);
    default:
        return ConnListModel::columnName(connListColumn(column));
    }
}
