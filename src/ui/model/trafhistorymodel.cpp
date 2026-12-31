#include "trafhistorymodel.h"

#include <QHash>
#include <QIcon>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitestmt.h>

#include <stat/conntrafids.h>
#include <util/dateutil.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>

#include "traflistmodel.h"

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Program",
    "HostName",
    "Port",
    "Protocol",
    "Direction",
    "Download",
    "Upload",
    "Sum",
};
static_assert(std::size(columnIds) == int(TrafHistoryColumn::Count));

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

const char *const startHourVar = ":start_hour";

struct GroupSql
{
    const char *columns;
    const char *groupBy;
};

// Adds the periods without traffic, down to the time
void addEmptyPeriods(QVector<TrafTimeBytes> &periods, const TrafUnitType &unitType, qint32 trafTime)
{
    while (periods.constLast().trafTime > trafTime) {
        const qint32 prevTime = unitType.addPeriods(periods.constLast().trafTime, -1);

        periods.append(TrafTimeBytes { .trafTime = prevTime });
    }
}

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
        return group() == TrafHistoryGroup::Ports;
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

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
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

QString TrafHistoryModel::rowText(int row) const
{
    constexpr TrafHistoryColumn columns[] = {
        TrafHistoryColumn::Program,
        TrafHistoryColumn::HostName,
        TrafHistoryColumn::Port,
        TrafHistoryColumn::Protocol,
        TrafHistoryColumn::Direction,
    };

    QStringList texts;

    for (const auto column : columns) {
        const QModelIndex index = this->index(row, int(column));
        // The direction is an icon with a tooltip
        const int role =
                (column == TrafHistoryColumn::Direction) ? Qt::ToolTipRole : Qt::DisplayRole;

        const QString text = data(index, role).toString();
        if (!text.isEmpty()) {
            texts << text;
        }
    }

    return texts.join(", ");
}

TrafUnitType::TrafType TrafHistoryModel::trafType() const
{
    switch (filter().period) {
    case HistoryPeriod::Last30Days:
        return TrafUnitType::TrafDaily;
    case HistoryPeriod::LastYear:
    case HistoryPeriod::All:
        return TrafUnitType::TrafMonthly;
    default:
        return TrafUnitType::TrafHourly;
    }
}

QVector<TrafTimeBytes> TrafHistoryModel::trafficPeriods(int row) const
{
    SqlConds conds = sqlConds();
    if (row >= 0) {
        fillRowConds(trafRowAt(row), conds);
    }

    const QString sql = "SELECT t.traf_time, SUM(t.in_bytes), SUM(t.out_bytes)"
                        "  FROM traffic_host_hour t"
            + conds.sqlWhere() + " GROUP BY t.traf_time ORDER BY t.traf_time DESC;";

    TrafUnitType unitType;
    unitType.setType(trafType());

    QVector<TrafTimeBytes> periods;
    periods.append(TrafTimeBytes { .trafTime = unitType.trafTimeAt(DateUtil::getUnixTime()) });

    const auto periodTime = [&](qint32 unixHour) {
        return unitType.trafTimeAt(DateUtil::toUnixTime(unixHour));
    };

    DbQuery(sqliteDb()).sql(sql).vars(conds.vars).walkRows([&](const SqliteStmt &stmt) {
        const qint32 trafTime = periodTime(stmt.columnInt(0));

        addEmptyPeriods(periods, unitType, trafTime);

        // Not of the future, when the clock was set back
        if (periods.constLast().trafTime == trafTime) {
            periods.last().bytes += { stmt.columnInt64(1), stmt.columnInt64(2) };
        }
        return true;
    });

    // All the traffic is from its first period
    const qint32 startHour = conds.vars.value(startHourVar).toInt();
    if (startHour != 0) {
        addEmptyPeriods(periods, unitType, periodTime(startHour));
    }

    return periods;
}

void TrafHistoryModel::fillRowConds(const TrafHistoryRow &trafRow, SqlConds &sqlConds) const
{
    // The DB's ids may be of others after the history's clearing
    if (hasColumn(TrafHistoryColumn::Program)) {
        sqlConds.add("t.app_id = (SELECT app_id FROM app WHERE path = :row_path)", ":row_path",
                trafRow.appPath);
    }

    if (isOtherHost(trafRow)) {
        sqlConds.add("t.host_id = :row_host_id", ":row_host_id", trafRow.hostId);
    } else if (hasColumn(TrafHistoryColumn::HostName)) {
        sqlConds.add("t.host_id = (SELECT host_id FROM host WHERE name = :row_host)", ":row_host",
                trafRow.remoteHost);
    }

    if (group() == TrafHistoryGroup::Ports) {
        sqlConds.add("t.port = :row_port", ":row_port", int(trafRow.remotePort));
        sqlConds.add("t.ip_proto = :row_ip_proto", ":row_ip_proto", int(trafRow.ipProto));
        sqlConds.add("t.inbound = :row_inbound", ":row_inbound", bool(trafRow.inbound));
    }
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
        sqlConds.add("t.traf_time >= :start_hour", startHourVar, DateUtil::getUnixHour(startTime));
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
            + sqlConds().sqlWhere() + " GROUP BY " + groupSql.groupBy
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
