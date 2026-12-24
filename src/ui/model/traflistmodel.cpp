#include "traflistmodel.h"

#include <QLocale>

#include <fortglobal.h>
#include <model/connlistmodel.h>
#include <stat/statmanager.h>
#include <stat/statsql.h>
#include <util/dateutil.h>
#include <util/iconcache.h>
#include <util/ioc/ioccontainer.h>

using namespace Fort;

namespace {

bool checkTrafType(TrafUnitType::TrafType type)
{
    if (type >= TrafUnitType::TrafHourly && type <= TrafUnitType::TrafTotal)
        return true;

    Q_UNREACHABLE();
    return false;
}

const char *getSqlMinTrafTime(TrafUnitType::TrafType type, const StatApp &app)
{
    static const char *const sqlSelectMinTrafApps[] = {
        StatSql::sqlSelectMinTrafAppHour,
        StatSql::sqlSelectMinTrafAppDay,
        StatSql::sqlSelectMinTrafAppMonth,
        StatSql::sqlSelectMinTrafAppTotal,
    };

    static const char *const sqlSelectMinTrafs[] = {
        StatSql::sqlSelectMinTrafHour,
        StatSql::sqlSelectMinTrafDay,
        StatSql::sqlSelectMinTrafMonth,
        StatSql::sqlSelectMinTrafTotal,
    };

    if (!checkTrafType(type))
        return nullptr;

    return (!app.isNull() ? sqlSelectMinTrafApps : sqlSelectMinTrafs)[type];
}

const char *getSqlSelectTraffic(TrafUnitType::TrafType type, const StatApp &app)
{
    static const char *const sqlSelectTrafApps[] = {
        StatSql::sqlSelectTrafAppHour,
        StatSql::sqlSelectTrafAppDay,
        StatSql::sqlSelectTrafAppMonth,
        StatSql::sqlSelectTrafAppTotal,
    };

    static const char *const sqlSelectTrafs[] = {
        StatSql::sqlSelectTrafHour,
        StatSql::sqlSelectTrafDay,
        StatSql::sqlSelectTrafMonth,
        StatSql::sqlSelectTrafTotal,
    };

    if (!checkTrafType(type))
        return nullptr;

    return (!app.isNull() ? sqlSelectTrafApps : sqlSelectTrafs)[type];
}

const char *getSqlSelectTrafficRange(TrafUnitType::TrafType type, const StatApp &app)
{
    static const char *const sqlSelectTrafAppRanges[] = {
        StatSql::sqlSelectTrafAppHourRange,
        StatSql::sqlSelectTrafAppDayRange,
        StatSql::sqlSelectTrafAppMonthRange,
    };

    static const char *const sqlSelectTrafRanges[] = {
        StatSql::sqlSelectTrafHourRange,
        StatSql::sqlSelectTrafDayRange,
        StatSql::sqlSelectTrafMonthRange,
    };

    if (type < TrafUnitType::TrafHourly || type > TrafUnitType::TrafMonthly)
        return nullptr;

    return (!app.isNull() ? sqlSelectTrafAppRanges : sqlSelectTrafRanges)[type];
}

// The period's traffic in the periods sorted from the latest one: the index skips the later ones
TrafBytes periodBytes(const QVector<TrafTimeBytes> &periods, int &index, qint32 trafTime)
{
    const int count = periods.size();

    while (index < count && periods.at(index).trafTime > trafTime) {
        ++index;
    }

    if (index < count && periods.at(index).trafTime == trafTime) {
        return periods.at(index).bytes;
    }

    return {};
}

}

TrafListModel::TrafListModel(QObject *parent) : TableItemModel(parent) { }

void TrafListModel::setUnit(TrafUnitType::TrafUnit v)
{
    if (m_unitType.unit() == v)
        return;

    m_unitType.setUnit(v);

    refreshLater();
}

void TrafListModel::setType(TrafUnitType::TrafType v)
{
    if (m_unitType.type() == v)
        return;

    m_unitType.setType(v);

    resetLater();
}

void TrafListModel::setApp(const StatApp &app)
{
    if (m_app == app)
        return;

    m_app = app;

    resetLater();
}

void TrafListModel::initialize()
{
    auto statManager = Fort::statManager();

    connect(statManager, &StatManager::trafficCleared, this, &TrafListModel::resetLater);
    connect(statManager, &StatManager::appTrafTotalsResetted, this, &TrafListModel::resetLater);
}

int TrafListModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);

    return m_trafCount;
}

int TrafListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(TrafListColumn::Count);
}

QVariant TrafListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return columnName(TrafListColumn(section));

    // Icon
    case Qt::DecorationRole:
        return headerDataDecoration(section);
    }

    return {};
}

QVariant TrafListModel::data(const QModelIndex &index, int role) const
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

QString TrafListModel::columnName(TrafListColumn column)
{
    switch (column) {
    case TrafListColumn::Date:
        return tr("Date");
    case TrafListColumn::Download:
        return tr("Download");
    case TrafListColumn::Upload:
        return tr("Upload");
    case TrafListColumn::Sum:
        return tr("Sum");
    }

    return {};
}

QVariant TrafListModel::headerDataDecoration(int section) const
{
    switch (TrafListColumn(section)) {
    case TrafListColumn::Download:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/true));
    case TrafListColumn::Upload:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/false));
    }

    return {};
}

QVariant TrafListModel::dataDisplay(const QModelIndex &index) const
{
    const int row = index.row();
    const int column = index.column();

    updateRowCache(row);

    switch (TrafListColumn(column)) {
    case TrafListColumn::Date:
        return m_unitType.formatTrafTime(m_trafRow.trafTime);
    case TrafListColumn::Download:
        return m_unitType.formatTrafUnit(m_trafRow.bytes.inBytes);
    case TrafListColumn::Upload:
        return m_unitType.formatTrafUnit(m_trafRow.bytes.outBytes);
    case TrafListColumn::Sum:
        return m_unitType.formatTrafUnit(m_trafRow.bytes.inBytes + m_trafRow.bytes.outBytes);
    }

    return {};
}

const TrafficRow &TrafListModel::trafficRowAt(int row) const
{
    updateRowCache(row);

    return m_trafRow;
}

QVector<TrafTimeBytes> TrafListModel::trafficPeriods(int row, int count) const
{
    count = qMin(count, m_trafCount - row);
    if (row < 0 || count <= 0)
        return {};

    const char *sqlSelectTrafficRange = getSqlSelectTrafficRange(type(), m_app);
    if (!sqlSelectTrafficRange) {
        return { trafficRowAt(row) };
    }

    const int lastRow = row + count - 1;
    const QVector<TrafTimeBytes> periods = statManager()->getTrafficRange(
            sqlSelectTrafficRange, getTrafTime(lastRow), getTrafTime(row), m_app);

    QVector<TrafTimeBytes> trafPeriods;
    trafPeriods.reserve(count);

    int index = 0;
    for (int r = row; r <= lastRow; ++r) {
        const qint32 trafTime = getTrafTime(r);

        trafPeriods.append({ trafTime, periodBytes(periods, index, trafTime) });
    }

    return trafPeriods;
}

int TrafListModel::rowByTime(qint32 trafTime, TrafUnitType::TrafType type) const
{
    if (type != this->type() || trafTime <= 0) {
        return (m_trafCount > 0) ? 0 : -1;
    }

    return getTrafRow(trafTime);
}

void TrafListModel::reset()
{
    const auto type = this->type();

    const char *sqlMinTrafTime = getSqlMinTrafTime(type, m_app);

    beginResetModel();

    invalidateRowCache();

    m_maxTrafTime = getMaxTrafTime(type);

    m_minTrafTime = statManager()->getTrafficTime(sqlMinTrafTime, m_app);
    if (m_minTrafTime == 0) {
        m_minTrafTime = m_maxTrafTime;
    }

    m_trafCount = getTrafCount(type, m_minTrafTime, m_maxTrafTime);

    endResetModel();
}

void TrafListModel::invalidateRowCache() const
{
    statManager()->flushTraffic();

    TableItemModel::invalidateRowCache();
}

bool TrafListModel::updateTableRow(const QVariantHash & /*vars*/, int row) const
{
    m_trafRow.trafTime = getTrafTime(row);

    const char *sqlSelectTraffic = getSqlSelectTraffic(type(), m_app);

    m_trafRow.bytes = statManager()->getTraffic(sqlSelectTraffic, m_trafRow.trafTime, m_app);

    return true;
}

qint32 TrafListModel::getTrafTime(int row) const
{
    switch (type()) {
    case TrafUnitType::TrafHourly:
        return m_maxTrafTime - row;
    case TrafUnitType::TrafDaily:
        return m_maxTrafTime - row * 24;
    case TrafUnitType::TrafMonthly:
        return DateUtil::addUnixMonths(m_maxTrafTime, -row);
    case TrafUnitType::TrafTotal:
        return m_minTrafTime;
    }
    return 0;
}

int TrafListModel::getTrafRow(qint32 trafTime) const
{
    if (m_trafCount == 0)
        return -1;

    if (trafTime < m_minTrafTime || trafTime > m_maxTrafTime)
        return -1;

    const qint32 rowTime = (m_maxTrafTime - m_minTrafTime + 1) / m_trafCount;
    if (rowTime == 0)
        return -1;

    const int row = (m_maxTrafTime - trafTime) / rowTime;

    return qBound(0, row, m_trafCount - 1);
}

qint32 TrafListModel::getTrafCount(
        TrafUnitType::TrafType type, qint32 minTrafTime, qint32 maxTrafTime)
{
    if (type == TrafUnitType::TrafTotal)
        return 1;

    const qint32 hours = maxTrafTime - minTrafTime + 1;
    if (type == TrafUnitType::TrafHourly)
        return hours;

    const qint32 days = hours / 24 + 1;
    if (type == TrafUnitType::TrafDaily)
        return days;

    const qint32 months = days / 30 + 1;
    if (type == TrafUnitType::TrafMonthly)
        return months;

    Q_UNREACHABLE();
    return 0;
}

qint32 TrafListModel::getMaxTrafTime(TrafUnitType::TrafType type)
{
    const qint64 unixTime = DateUtil::getUnixTime();

    switch (type) {
    case TrafUnitType::TrafTotal:
        Q_FALLTHROUGH();
    case TrafUnitType::TrafHourly:
        return DateUtil::getUnixHour(unixTime);
    case TrafUnitType::TrafDaily:
        return DateUtil::getUnixDay(unixTime);
    case TrafUnitType::TrafMonthly:
        return DateUtil::getUnixMonth(unixTime);
    }

    Q_UNREACHABLE();
    return 0;
}
