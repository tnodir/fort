#include "servicelistmodel.h"

#include <QIcon>

#include <activity/activitymanager.h>
#include <fortglobal.h>
#include <manager/serviceinfomanager.h>
#include <util/iconcache.h>
#include <util/ioc/ioccontainer.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "ServiceName",
    "DisplayName",
    "ProcessId",
    "CommandLine",
};

QString serviceSearchText(const ServiceInfo &info)
{
    QStringList list = { info.realServiceName, info.displayName };

    if (info.processId != 0) {
        list.append(QString::number(info.processId));
    }

    if (!info.commandLine.isEmpty()) {
        list.append(info.commandLine);
    }

    return list.join('\n');
}

int compareServiceInfos(const ServiceInfo &a, const ServiceInfo &b, int column)
{
    switch (column) {
    case 0:
        return a.realServiceName.compare(b.realServiceName, Qt::CaseInsensitive);
    case 1:
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive);
    case 2:
        return int(a.processId > b.processId) - int(a.processId < b.processId);
    case 3:
        return a.commandLine.compare(b.commandLine, Qt::CaseInsensitive);
    }
    return 0;
}

void fillCommandLines(QVector<ServiceInfo> &services)
{
    const auto cmdLines = activityManager()->serviceCommandLines();

    for (auto &info : services) {
        info.commandLine = cmdLines.value(info.processId);
    }
}

}

ServiceListModel::ServiceListModel(QObject *parent) : TableItemModel(parent) { }

void ServiceListModel::initialize()
{
    m_allServices = ServiceInfoManager::loadServiceInfoList();

    fillCommandLines(m_allServices);

    updateServices();
}

void ServiceListModel::setTextFilter(const QString &filter)
{
    if (m_textFilter == filter)
        return;

    m_textFilter = filter;
    m_textMatcher.setFilter(filter);

    updateServices();
}

void ServiceListModel::updateServices()
{
    m_services.clear();

    for (const auto &info : std::as_const(m_allServices)) {
        if (m_textMatcher.isMatched(serviceSearchText(info))) {
            m_services.append(info);
        }
    }

    sortServices();

    reset();
}

void ServiceListModel::sortServices()
{
    if (m_sortColumn < 0)
        return;

    const int column = m_sortColumn;
    const bool isAscending = (m_sortOrder == Qt::AscendingOrder);

    std::stable_sort(
            m_services.begin(), m_services.end(), [=](const ServiceInfo &a, const ServiceInfo &b) {
                const int res = compareServiceInfos(a, b, column);
                return isAscending ? (res < 0) : (res > 0);
            });
}

int ServiceListModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);

    return services().size();
}

int ServiceListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(std::size(columnIds));
}

QVariant ServiceListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return headerDataDisplay(section);

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant ServiceListModel::data(const QModelIndex &index, int role) const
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

void ServiceListModel::sort(int column, Qt::SortOrder order)
{
    if (m_sortColumn == column && m_sortOrder == order)
        return;

    m_sortColumn = column;
    m_sortOrder = order;

    sortServices();

    reset();
}

QVariant ServiceListModel::headerDataDisplay(int section) const
{
    switch (section) {
    case 0:
        return tr("Service Name");
    case 1:
        return tr("Display Name");
    case 2:
        return "PID";
    case 3:
        return tr("Command Line");
    }
    return {};
}

QVariant ServiceListModel::dataDisplay(const QModelIndex &index) const
{
    const int row = index.row();
    const int column = index.column();

    const auto &info = serviceInfoAt(row);

    switch (column) {
    case 0:
        return info.realServiceName;
    case 1:
        return info.displayName;
    case 2:
        return dataDisplayProcessId(info);
    case 3:
        return info.commandLine;
    }

    return {};
}

QVariant ServiceListModel::dataDisplayProcessId(const ServiceInfo &info) const
{
    return (info.processId == 0) ? QVariant() : QVariant(info.processId);
}

QVariant ServiceListModel::dataToolTip(const QModelIndex &index) const
{
    const QVariant text = dataDisplay(index);

    if (index.column() != 0)
        return text;

    const auto &info = serviceInfoAt(index.row());

    const QString trackText = trackStatusText(info);
    if (trackText.isEmpty())
        return text;

    // The isolated name doesn't set the text's direction
    return QString(QChar(0x2068) + text.toString() + QChar(0x2069) + "\n\n" + trackText);
}

QVariant ServiceListModel::dataDecoration(const QModelIndex &index) const
{
    const int column = index.column();

    if (column == 0) {
        const int row = index.row();

        const auto &info = serviceInfoAt(row);

        if (info.isTracked()) {
            return IconCache::icon(trackIconPath(info));
        }
    }

    return {};
}

QString ServiceListModel::trackStatusText(const ServiceInfo &info) const
{
    if (info.isTrackReset)
        return tr("The changes were reset by the system. Make the service trackable again.");

    if (!info.isTrackPending())
        return {};

    return info.isRestartable() ? tr("Please restart the service to apply the changes.")
                                : tr("Please restart the computer to apply the changes.");
}

QString ServiceListModel::trackIconPath(const ServiceInfo &info)
{
    if (info.isTrackReset)
        return ":/icons/error.png";

    return info.isTrackPending() ? ":/icons/cross.png" : ":/icons/tick.png";
}

Qt::ItemFlags ServiceListModel::flagIsEnabled(const QModelIndex &index) const
{
    const int row = index.row();

    const auto &info = serviceInfoAt(row);

    return info.isHostSplitDisabled ? Qt::NoItemFlags : Qt::ItemIsEnabled;
}

bool ServiceListModel::updateTableRow(const QVariantHash & /*vars*/, int /*row*/) const
{
    return true;
}

const ServiceInfo &ServiceListModel::serviceInfoAt(int index) const
{
    if (index < 0 || index >= services().size()) {
        static const ServiceInfo g_nullServiceInfo;
        return g_nullServiceInfo;
    }
    return services()[index];
}

int ServiceListModel::serviceIndex(const QString &serviceName) const
{
    const auto &list = services();

    const auto it = std::find_if(list.constBegin(), list.constEnd(), [&](const ServiceInfo &info) {
        return info.serviceName.compare(serviceName, Qt::CaseInsensitive) == 0;
    });

    return (it != list.constEnd()) ? int(it - list.constBegin()) : -1;
}
