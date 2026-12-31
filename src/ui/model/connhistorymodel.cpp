#include "connhistorymodel.h"

#include <QIcon>

#include <sqlite/sqlitestmt.h>

#include <util/conf/filterlinetext.h>
#include <util/dateutil.h>
#include <util/iconcache.h>
#include <util/net/netdbutil.h>
#include <util/net/netformatutil.h>

#include "traflistmodel.h"

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Program",
    "FileName",
    "FilePath",
    "ProcessId",
    "Protocol",
    "LocalIp",
    "LocalPort",
    "RemoteHostName",
    "RemoteIp",
    "RemotePort",
    "Country",
    "Direction",
    "Reason",
    "Download",
    "Upload",
    "Sum",
    "Duration",
    "Time",
};
static_assert(std::size(columnIds) == int(ConnHistoryColumn::Count));

// The same columns of the Connections, ConnListColumn::Count: none
inline constexpr ConnListColumn connListColumns[] = {
    ConnListColumn::Program,
    ConnListColumn::FileName,
    ConnListColumn::FilePath,
    ConnListColumn::ProcessId,
    ConnListColumn::Protocol,
    ConnListColumn::LocalIp,
    ConnListColumn::LocalPort,
    ConnListColumn::RemoteHostName,
    ConnListColumn::RemoteIp,
    ConnListColumn::RemotePort,
    ConnListColumn::Country,
    ConnListColumn::Direction,
    ConnListColumn::Reason,
    ConnListColumn::Count, // Download
    ConnListColumn::Count, // Upload
    ConnListColumn::Count, // Sum
    ConnListColumn::Count, // Duration
    ConnListColumn::Time,
};
static_assert(std::size(connListColumns) == int(ConnHistoryColumn::Count));

ConnListColumn connListColumn(ConnHistoryColumn column)
{
    return connListColumns[int(column)];
}

bool isIconColumn(ConnHistoryColumn column)
{
    return column >= ConnHistoryColumn::Country && column <= ConnHistoryColumn::Reason;
}

qint64 columnBytes(const TrafBytes &bytes, ConnHistoryColumn column)
{
    switch (column) {
    case ConnHistoryColumn::Download:
        return bytes.inBytes;
    case ConnHistoryColumn::Upload:
        return bytes.outBytes;
    default:
        return bytes.sum();
    }
}

bool isTrafColumn(ConnHistoryColumn column)
{
    return column >= ConnHistoryColumn::Download && column <= ConnHistoryColumn::Sum;
}

}

ConnHistoryModel::ConnHistoryModel(QObject *parent) : HistoryModel(parent)
{
    setSortColumn(int(ConnHistoryColumn::Time));
    setSortOrder(Qt::DescendingOrder);
}

int ConnHistoryModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ConnHistoryColumn::Count);
}

QVariant ConnHistoryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    const auto column = ConnHistoryColumn(section);

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return headerDataDisplay(column, role);

    // Icon
    case Qt::DecorationRole:
        return IconCache::icon(ConnListModel::columnIconPath(connListColumn(column)));

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant ConnHistoryModel::headerDataDisplay(ConnHistoryColumn column, int role) const
{
    if (role == Qt::DisplayRole) {
        return isIconColumn(column) ? QString() : columnName(column);
    }

    if (isTrafColumn(column)) {
        return columnName(column) + '\n' + tr("Of the whole connection, not only of the period");
    }

    if (column == ConnHistoryColumn::Duration) {
        return columnName(column) + '\n' + tr("Till the last traffic for an opened connection");
    }

    return columnName(column);
}

QVariant ConnHistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const auto &connRow = connRowAt(index.row());
    if (connRow.isNull())
        return {};

    const auto column = ConnHistoryColumn(index.column());

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(connRow, column, role);

    // Icon
    case Qt::DecorationRole:
        if (column == ConnHistoryColumn::Duration) {
            return connRow.opened ? IconCache::icon(":/icons/connect.png") : QIcon();
        }
        break;
    }

    return ConnListModel::connData(connRow, connListColumn(column), role);
}

QVariant ConnHistoryModel::dataDisplay(
        const ConnHistoryRow &connRow, ConnHistoryColumn column, int role) const
{
    switch (column) {
    case ConnHistoryColumn::RemoteHostName:
        // Not looked up: the address may be of another host now
        return ConnListModel::recordedHostText(connRow, role);
    case ConnHistoryColumn::Download:
    case ConnHistoryColumn::Upload:
    case ConnHistoryColumn::Sum:
        return unitType().formatTrafUnit(columnBytes(connRow.bytes, column));
    case ConnHistoryColumn::Duration:
        return durationText(connRow, role);
    default:
        return ConnListModel::connData(connRow, connListColumn(column), role);
    }
}

QString ConnHistoryModel::durationText(const ConnHistoryRow &connRow, int role)
{
    if (role == Qt::ToolTipRole && connRow.opened) {
        return tr("Opened connection");
    }

    return DateUtil::formatDuration(connRow.duration());
}

const ConnHistoryRow &ConnHistoryModel::connRowAt(int row) const
{
    updateRowCache(row);

    return m_connRow;
}

QString ConnHistoryModel::rowsAsFilter(const QVector<int> &rows) const
{
    return FilterLineText::connsAddressesText(
            rows.size(), [&](int index) -> Conn { return connRowAt(rows[index]); });
}

bool ConnHistoryModel::updateTableRow(const QVariantHash & /*vars*/, int row) const
{
    if (row >= m_connRows.size())
        return false;

    m_connRow = m_connRows[row];

    return true;
}

void ConnHistoryModel::appendRow(const SqliteStmt &stmt)
{
    ConnHistoryRow connRow;
    ConnListModel::fillConnRow(connRow, stmt);

    constexpr int column = ConnListModel::connRowColumnCount;

    connRow.endTime = stmt.columnInt64(column);
    connRow.bytes = { stmt.columnInt64(column + 1), stmt.columnInt64(column + 2) };
    connRow.opened = stmt.columnBool(column + 3);

    m_connRows.append(connRow);
}

// The rowid may be used by another connection after the history's clearing.
// Its low bits differ for the connections of the same second
qint64 ConnHistoryModel::rowIdAt(int row) const
{
    constexpr int idBits = 30;

    const auto &connRow = m_connRows[row];
    const qint64 idMask = (qint64(1) << idBits) - 1;

    return (connRow.connTime.toSecsSinceEpoch() << idBits) | (connRow.connId & idMask);
}

void ConnHistoryModel::fillConds(SqlConds &sqlConds) const
{
    const qint64 startTime = filter().startTime();
    if (startTime != 0) {
        // An opened connection may have no traffic in the period
        sqlConds.add("(t.end_time >= :start_time OR t.conn_id IN (SELECT conn_id FROM conn_flow))",
                ":start_time", startTime);
    }

    if (filter().onlyOpened) {
        sqlConds.add("t.conn_id IN (SELECT conn_id FROM conn_flow)");
    }

    HistoryModel::fillConds(sqlConds);
}

void ConnHistoryModel::fillHostCond(SqlConds &sqlConds) const
{
    const QString &hostName = filter().hostName;

    ip_addr_t ip;
    bool isIPv6 = false;

    if (!NetFormatUtil::textToIp(hostName, ip, isIPv6)) {
        sqlConds.add("t.remote_host = :host_name", ":host_name", hostName);
        return;
    }

    // The host without a name
    sqlConds.add("t.remote_host IS NULL");

    if (isIPv6) {
        sqlConds.add("t.remote_ip6 = :host_ip", ":host_ip", NetDbUtil::ip6Var(ip, isIPv6));
    } else {
        sqlConds.add("t.remote_ip = :host_ip", ":host_ip", NetDbUtil::ip4Var(ip, isIPv6));
    }
}

QString ConnHistoryModel::sqlTermHostCond(const SearchTerm &term, SqlConds &sqlConds) const
{
    const QString nameCond = sqlTermNameCond("t.remote_host", term);
    if (!term.isIp)
        return nameCond;

    const QString ipVarName = term.varName + "_ip";
    sqlConds.vars.insert(ipVarName,
            term.isIPv6 ? NetDbUtil::ip6Var(term.ip, term.isIPv6)
                        : NetDbUtil::ip4Var(term.ip, term.isIPv6));

    return nameCond + " OR " + (term.isIPv6 ? "t.remote_ip6 = " : "t.remote_ip = ") + ipVarName;
}

QString ConnHistoryModel::sqlTotals() const
{
    return "SELECT COUNT(*), SUM(t.in_bytes), SUM(t.out_bytes) FROM conn t";
}

HistoryModel::AppText ConnHistoryModel::sortAppText() const
{
    switch (ConnHistoryColumn(sortColumn())) {
    case ConnHistoryColumn::Program:
        return AppTextName;
    case ConnHistoryColumn::FileName:
        return AppTextFileName;
    case ConnHistoryColumn::FilePath:
        return AppTextFilePath;
    default:
        return AppTextNone;
    }
}

// The first columns are of the ConnListModel::fillConnRow()
QString ConnHistoryModel::sqlBase() const
{
    return "SELECT"
           "    t.conn_id,"
           "    t.app_id,"
           "    t.conn_time,"
           "    t.process_id,"
           "    t.reason,"
           "    0 AS blocked,"
           "    0 AS dropped,"
           "    0 AS alerted,"
           "    t.terminated,"
           "    t.inherited,"
           "    t.injected,"
           "    0 AS proxied,"
           "    t.proxy_relay,"
           "    t.proxy_id,"
           "    t.inbound,"
           "    t.ip_proto,"
           "    t.local_port,"
           "    t.remote_port,"
           "    t.local_ip,"
           "    t.remote_ip,"
           "    t.local_ip6,"
           "    t.remote_ip6,"
           "    t.remote_host,"
           "    t.country,"
           "    t.zone_id,"
           "    t.rule_id,"
           "    0 AS loopback,"
           "    t.local_net,"
           "    a.conf_app_id,"
           "    a.path,"
           "    ia.conf_app_id,"
           "    ia.path,"
           "    t.end_time,"
           "    t.in_bytes,"
           "    t.out_bytes,"
           "    t.conn_id IN (SELECT conn_id FROM conn_flow)"
           "  FROM conn t"
           "    JOIN app a ON a.app_id = t.app_id"
           "    LEFT JOIN app ia ON ia.app_id = t.inherit_app_id";
}

// Only the ids are sorted at first: sorting the whole rows of a million is 10 times slower
QString ConnHistoryModel::sqlWhere() const
{
    return " WHERE t.conn_id IN (SELECT t.conn_id FROM conn t" + sqlConds().sqlWhere() + sqlOrder()
            + " LIMIT " + QString::number(maxRowCount) + ")";
}

QString ConnHistoryModel::sqlOrderColumn() const
{
    // The IPv4 addresses are stored as signed
    static const QString orderRemoteIp = "t.remote_ip6 %1, t.remote_ip & 0xFFFFFFFF";

    static const QStringList orderColumns = {
        sqlAppOrder(), // Program
        sqlAppOrder(), // FileName
        sqlAppOrder(), // FilePath
        "t.process_id", // ProcessId
        "t.ip_proto", // Protocol
        "t.local_ip6 %1, t.local_ip & 0xFFFFFFFF", // LocalIp
        "t.local_port", // LocalPort
        "t.remote_host IS NULL %1, LOWER(t.remote_host) %1, " + orderRemoteIp, // RemoteHostName
        orderRemoteIp, // RemoteIp
        "t.remote_port", // RemotePort
        "t.country", // Country
        "t.inbound", // Direction
        "t.reason", // Reason
        "t.in_bytes", // Download
        "t.out_bytes", // Upload
        "t.in_bytes + t.out_bytes", // Sum
        "t.end_time - t.conn_time", // Duration
        "t.conn_time", // Time
    };

    Q_ASSERT(sortColumn() >= 0 && sortColumn() < orderColumns.size());

    const QString order = sqlOrderAsc();
    QString columns = orderColumns.at(sortColumn());

    // The equal ones by the time, the newest at first
    return columns.replace(" %1", order) + order + ", t.conn_time DESC, t.conn_id DESC";
}

QString ConnHistoryModel::columnName(ConnHistoryColumn column)
{
    switch (column) {
    case ConnHistoryColumn::Download:
        return TrafListModel::columnName(TrafListColumn::Download);
    case ConnHistoryColumn::Upload:
        return TrafListModel::columnName(TrafListColumn::Upload);
    case ConnHistoryColumn::Sum:
        return TrafListModel::columnName(TrafListColumn::Sum);
    case ConnHistoryColumn::Duration:
        return tr("Duration");
    default:
        return ConnListModel::columnName(connListColumn(column));
    }
}
