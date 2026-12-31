#include "speedlimitlistmodel.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/confspeedlimitmanager.h>
#include <conf/conftimeperiodmanager.h>
#include <driver/drivercommon.h>
#include <fortglobal.h>
#include <model/connlistmodel.h>
#include <util/formatutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Name",
    "Queue",
    "Dropped",
    "Direction",
    "ModTime",
};
static_assert(std::size(columnIds) == int(SpeedLimitListColumn::Count));

const QLoggingCategory LC("model.speedLimitList");

using dataDisplay_func = QVariant (*)(
        const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus &status, int role);

QVariant dataDisplayName(
        const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus & /*status*/, int /*role*/)
{
    return QString("%1) %2").arg(
            QString::number(speedLimitRow.limitId), SpeedLimitListModel::menuLabel(speedLimitRow));
}

QVariant dataDisplayQueue(
        const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus &status, int /*role*/)
{
    if (!status.isValid)
        return {};

    const QString queuedText = FormatUtil::formatDataSize(qint64(status.queuedBytes));

    if (speedLimitRow.bufferSize == 0)
        return queuedText;

    return queuedText + " / " + FormatUtil::formatDataSize(speedLimitRow.bufferSize);
}

QVariant dataDisplayDropped(
        const SpeedLimitRow & /*speedLimitRow*/, const SpeedLimitStatus &status, int role)
{
    if (!status.isValid)
        return {};

    if (role == Qt::ToolTipRole) {
        return SpeedLimitListModel::tr("Buffer overflow: %1\nPacket loss: %2")
                .arg(QString::number(status.droppedCount), QString::number(status.lostCount));
    }

    return QString::number(status.droppedCount + status.lostCount);
}

QVariant dataDisplayDirection(
        const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus & /*status*/, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return ConnListModel::directionText(speedLimitRow.inbound);
}

QVariant dataDisplayModTime(
        const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus & /*status*/, int /*role*/)
{
    return speedLimitRow.modTime;
}

static const dataDisplay_func dataDisplay_funcList[] = {
    &dataDisplayName,
    &dataDisplayQueue,
    &dataDisplayDropped,
    &dataDisplayDirection,
    &dataDisplayModTime,
};

static_assert(std::size(dataDisplay_funcList) == int(SpeedLimitListColumn::Count));

QVariant dataProgressQueue(const SpeedLimitRow &speedLimitRow, const SpeedLimitStatus &status)
{
    const quint32 bufferSize = speedLimitRow.bufferSize;

    if (!status.isValid || bufferSize == 0)
        return {};

    const quint64 percent = status.queuedBytes * 100 / bufferSize;

    return int(qMin(percent, quint64(100)));
}

}

SpeedLimitListModel::SpeedLimitListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *SpeedLimitListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void SpeedLimitListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confSpeedLimitManager = Fort::dependency<ConfSpeedLimitManager>();
    auto confTimePeriodManager = Fort::dependency<ConfTimePeriodManager>();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confSpeedLimitManager, &ConfSpeedLimitManager::speedLimitAdded, this,
            &TableItemModel::reset);
    connect(confSpeedLimitManager, &ConfSpeedLimitManager::speedLimitRemoved, this,
            &TableItemModel::reset);
    connect(confSpeedLimitManager, &ConfSpeedLimitManager::speedLimitUpdated, this,
            &TableItemModel::refresh);

    // The Time Periods' names are shown, the deleted Time Period is cleared from the Speed Limits
    connect(confTimePeriodManager, &ConfTimePeriodManager::timePeriodRemoved, this,
            &TableItemModel::refresh);
    connect(confTimePeriodManager, &ConfTimePeriodManager::timePeriodUpdated, this,
            &TableItemModel::refresh);
}

int SpeedLimitListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(SpeedLimitListColumn::Count);
}

QVariant SpeedLimitListModel::headerData(int section, Qt::Orientation orientation, int role) const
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

QVariant SpeedLimitListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
    case ProgressRole:
        return dataDisplay(index, role);

    // Icon
    case Qt::DecorationRole:
        return dataDecoration(index);

    // Enabled
    case Qt::CheckStateRole:
        return dataCheckState(index);
    }

    return {};
}

QVariant SpeedLimitListModel::headerDataDisplay(int section, int role) const
{
    const auto column = SpeedLimitListColumn(section);

    if (role == Qt::DisplayRole && column == SpeedLimitListColumn::Direction)
        return {};

    return columnName(column);
}

QVariant SpeedLimitListModel::headerDataDecoration(int section) const
{
    if (SpeedLimitListColumn(section) == SpeedLimitListColumn::Direction) {
        return IconCache::icon(":/icons/direction_in_out.png");
    }

    return {};
}

QVariant SpeedLimitListModel::dataDisplay(const QModelIndex &index, int role) const
{
    const int column = index.column();

    const auto &speedLimitRow = speedLimitRowAt(index.row());
    if (speedLimitRow.isNull())
        return {};

    const auto status = DriverCommon::speedLimitStatus(m_statusData, speedLimitRow.limitId);

    if (role == ProgressRole) {
        if (column != int(SpeedLimitListColumn::Queue))
            return {};

        return dataProgressQueue(speedLimitRow, status);
    }

    const dataDisplay_func func = dataDisplay_funcList[column];

    return func(speedLimitRow, status, role);
}

QVariant SpeedLimitListModel::dataDecoration(const QModelIndex &index) const
{
    if (SpeedLimitListColumn(index.column()) != SpeedLimitListColumn::Direction)
        return {};

    const auto &speedLimitRow = speedLimitRowAt(index.row());
    if (speedLimitRow.isNull())
        return {};

    return IconCache::icon(ConnListModel::directionIconPath(speedLimitRow.inbound));
}

QVariant SpeedLimitListModel::dataCheckState(const QModelIndex &index) const
{
    if (index.column() == 0) {
        const auto &speedLimitRow = speedLimitRowAt(index.row());
        return speedLimitRow.enabled ? Qt::Checked : Qt::Unchecked;
    }

    return {};
}

bool SpeedLimitListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    Q_UNUSED(value);

    if (!index.isValid())
        return false;

    switch (role) {
    case Qt::CheckStateRole:
        const auto &speedLimitRow = speedLimitRowAt(index.row());
        return confSpeedLimitManager()->updateSpeedLimitEnabled(
                speedLimitRow.limitId, !speedLimitRow.enabled);
    }

    return false;
}

Qt::ItemFlags SpeedLimitListModel::flagIsUserCheckable(const QModelIndex &index) const
{
    return index.column() == 0 ? Qt::ItemIsUserCheckable : Qt::NoItemFlags;
}

const SpeedLimitRow &SpeedLimitListModel::speedLimitRowAt(int row) const
{
    updateRowCache(row);

    return m_speedLimitRow;
}

QString SpeedLimitListModel::menuLabel(const SpeedLimitRow &speedLimitRow)
{
    const quint8 periodId = speedLimitRow.periodEnabled ? speedLimitRow.periodId : 0;

    return speedLimitRow.menuLabel(confTimePeriodManager()->timePeriodNameById(periodId));
}

void SpeedLimitListModel::setStatusData(const QByteArray &v)
{
    if (m_statusData == v)
        return;

    m_statusData = v;

    emitColumnsChanged(int(SpeedLimitListColumn::Queue), int(SpeedLimitListColumn::Dropped));
}

QString SpeedLimitListModel::columnName(const SpeedLimitListColumn column)
{
    const QStringList columnNames = {
        tr("Speed Limit"),
        tr("Queue"),
        tr("Dropped"),
        tr("Direction"),
        tr("Change Time"),
    };

    return columnNames.value(int(column));
}

bool SpeedLimitListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    return updateSpeedLimitRow(sql(), vars, m_speedLimitRow);
}

bool SpeedLimitListModel::updateSpeedLimitRow(
        const QString &sql, const QVariantHash &vars, SpeedLimitRow &speedLimitRow) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepareRow(stmt))
        return false;

    speedLimitRow.limitId = stmt.columnInt(0);
    speedLimitRow.enabled = stmt.columnBool(1);
    speedLimitRow.inbound = stmt.columnBool(2);
    speedLimitRow.periodEnabled = stmt.columnBool(3);
    speedLimitRow.periodId = stmt.columnInt(4);
    speedLimitRow.packetLoss = stmt.columnInt(5);
    speedLimitRow.latency = stmt.columnUInt(6);
    speedLimitRow.kbps = stmt.columnUInt(7);
    speedLimitRow.bufferSize = stmt.columnUInt(8);
    speedLimitRow.name = stmt.columnText(9);
    speedLimitRow.notes = stmt.columnText(10);
    speedLimitRow.modTime = stmt.columnDateTime(11);

    return true;
}

QString SpeedLimitListModel::sqlBase() const
{
    return "SELECT"
           "    limit_id,"
           "    enabled,"
           "    inbound,"
           "    period_enabled,"
           "    period_id,"
           "    packet_loss,"
           "    latency,"
           "    kbps,"
           "    bufsize,"
           "    name,"
           "    notes,"
           "    mod_time"
           "  FROM speed_limit";
}
