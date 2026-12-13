#include "applistmodelheaderdata.h"

#include <QFont>

#include <util/iconcache.h>

#include "applistmodel.h"

namespace {

bool isIconColumn(AppListColumn column)
{
    switch (column) {
    case AppListColumn::Zones:
    case AppListColumn::Filters:
    case AppListColumn::Rule:
    case AppListColumn::Groups:
    case AppListColumn::SpeedLimits:
    case AppListColumn::Proxy:
    case AppListColumn::Scheduled:
        return true;
    }
    return false;
}

}

AppListModelHeaderData::AppListModelHeaderData(int column, int role) :
    m_column(column), m_role(role)
{
}

QVariant AppListModelHeaderData::headerDataDisplay() const
{
    if (role() != Qt::ToolTipRole && isIconColumn(AppListColumn(column())))
        return {};

    return AppListModel::columnName(AppListColumn(column()));
}

QVariant AppListModelHeaderData::headerDataDecoration() const
{
    switch (AppListColumn(column())) {
    case AppListColumn::Zones:
        return IconCache::icon(":/icons/ip_class.png");
    case AppListColumn::Filters:
        return IconCache::icon(":/icons/filter.png");
    case AppListColumn::Rule:
        return IconCache::icon(":/icons/script.png");
    case AppListColumn::Groups:
        return IconCache::icon(":/icons/application_double.png");
    case AppListColumn::SpeedLimits:
        return IconCache::icon(":/icons/speedometer.png");
    case AppListColumn::Proxy:
        return IconCache::icon(":/icons/link.png");
    case AppListColumn::Scheduled:
        return IconCache::icon(":/icons/time.png");
    }
    return {};
}
