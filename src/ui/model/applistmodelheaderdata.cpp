#include "applistmodelheaderdata.h"

#include <QFont>

#include <util/iconcache.h>

#include "applistmodel.h"

namespace {

// Null: the column's header is a text
const char *headerIconPath(int column)
{
    static constexpr const char *iconPaths[] = {
        nullptr, // Name
        ":/icons/ip_class.png", // Zones
        ":/icons/filter.png", // Filters
        ":/icons/script.png", // Rule
        ":/icons/application_double.png", // Groups
        nullptr, // Group
        ":/icons/speedometer.png", // Speed Limits
        ":/icons/link.png", // Proxy
        ":/icons/network_adapter.png", // Interface
        ":/icons/time.png", // Scheduled
        nullptr, // Action
        nullptr, // File Path
        nullptr, // Publisher
        nullptr, // VirusTotal
        nullptr, // Notes
        nullptr, // Creation Time
    };

    static_assert(std::size(iconPaths) == int(AppListColumn::Count));

    return iconPaths[column];
}

}

AppListModelHeaderData::AppListModelHeaderData(int column, int role) :
    m_column(column), m_role(role)
{
}

QVariant AppListModelHeaderData::headerDataDisplay() const
{
    if (role() != Qt::ToolTipRole && headerIconPath(column()))
        return {};

    return AppListModel::columnName(AppListColumn(column()));
}

QVariant AppListModelHeaderData::headerDataDecoration() const
{
    const char *iconPath = headerIconPath(column());
    if (!iconPath)
        return {};

    return IconCache::icon(iconPath);
}
