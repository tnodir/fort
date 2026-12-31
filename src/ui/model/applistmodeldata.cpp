#include "applistmodeldata.h"

#include <QGuiApplication>
#include <QPalette>

#include <appinfo/appinfocache.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confrulemanager.h>
#include <conf/confspeedlimitmanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <model/proxylistmodel.h>
#include <util/bitutil.h>
#include <util/dateutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>
#include <util/stringutil.h>

#include "applistmodel.h"

using namespace Fort;

namespace {

inline constexpr QColor alertColor = QColorConstants::Svg::orange;
inline constexpr QColor allowColor = QColorConstants::Svg::green;
inline constexpr QColor blockColor = QColorConstants::Svg::red;
inline constexpr QColor askColor = QColorConstants::Svg::royalblue;
inline constexpr QColor killProcessColor = QColorConstants::Svg::magenta;

QVariant dataDisplayName(const App &app, int role)
{
    return app.appName
            + (role == Qt::ToolTipRole && !app.notes.isEmpty() ? "\n\n" + app.notes : QString());
}

App::Action appActualAction(const App &app)
{
    return app.publisherAllowed ? App::ActionAllow : app.action();
}

QVariant dataDisplayAction(const App &app, int role)
{
    if (app.publisherAllowed) {
        const QString text = ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW);

        return (role == Qt::ToolTipRole)
                ? text + '\n' + AppListModel::tr("By the trusted publisher, else asked")
                : text;
    }

    if (app.killProcess) {
        return AppListModel::tr("Kill Process");
    }

    if (app.blocked) {
        return ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_BLOCK);
    }

    if (app.ask) {
        return ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK);
    }

    if (role == Qt::ToolTipRole && app.blockInet) {
        return AppListModel::tr("Block Internet Traffic");
    }

    return ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW);
}

QVariant dataDisplayZones(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    auto confZoneManager = Fort::confZoneManager();

    QStringList list;

    const auto acceptNames = confZoneManager->zoneNamesByMask(app.zones.accept_mask);
    if (!acceptNames.isEmpty()) {
        list << AppListModel::tr("Allowed Zones:");
        list << acceptNames;
    }

    const auto rejectNames = confZoneManager->zoneNamesByMask(app.zones.reject_mask);
    if (!rejectNames.isEmpty()) {
        if (!acceptNames.isEmpty()) {
            list << QString();
        }

        list << AppListModel::tr("Blocked Zones:");
        list << rejectNames;
    }

    return list.join('\n');
}

QVariant dataDisplayFilters(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    QStringList list;

    if (app.blockInbound) {
        list << AppListModel::tr("Block Inbound Connections");
    }

    if (app.blockOutbound) {
        list << AppListModel::tr("Block Outbound Connections");
    }

    if (app.blockInet) {
        list << AppListModel::tr("Block Internet Traffic");
    }

    if (app.blockLan) {
        list << AppListModel::tr("Block LAN Traffic");
    }

    if (!app.filtersText.isEmpty()) {
        if (!list.isEmpty()) {
            list << QString();
        }

        list << app.filtersText;
    }

    return list.join('\n');
}

QVariant dataDisplayRule(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    if (!app.hasRule())
        return {};

    return confRuleManager()->ruleNamesByIds(app.ruleSet).join('\n');
}

QVariant dataDisplayScheduled(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    if (app.scheduleTime.isNull())
        return {};

    const QTime timeLeft = DateUtil::timeLeft(app.scheduleTime);
    const auto timeLeftStr = DateUtil::formatTimeLeft(timeLeft);

    return DateUtil::localeDateTime(app.scheduleTime) + '\n'
            + AppListModel::tr("Time left: %1").arg(timeLeftStr);
}

QVariant dataDisplayGroups(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return confGroupManager()->groupNamesByMask(app.groups).join('\n');
}

QVariant dataDisplayGroup(const App &app, int role)
{
    if (role == Qt::ToolTipRole) {
        return dataDisplayGroups(app, role);
    }

    if (!app.hasGroup())
        return {};

    const int groupIndex = BitUtil::bitScanReverse(app.groups);
    const QString name = confGroupManager()->groupNameById(groupIndex + 1);

    const int restCount = BitUtil::bitCount(app.groups) - 1;

    return StringUtil::textWithDetails(
            name, (restCount != 0) ? '+' + QString::number(restCount) : QString());
}

QVariant dataDisplaySpeedLimits(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    auto confSpeedLimitManager = Fort::confSpeedLimitManager();

    const FORT_SPEED_LIMIT_IDS speedLimits = app.activeSpeedLimits();

    QStringList list;

    if (speedLimits.in_limit_id != 0) {
        list << confSpeedLimitManager->speedLimitNameById(speedLimits.in_limit_id);
    }

    if (speedLimits.out_limit_id != 0) {
        list << confSpeedLimitManager->speedLimitNameById(speedLimits.out_limit_id);
    }

    return list.join('\n');
}

bool isAppProxied(const App &app)
{
    return app.activeProxyId(Fort::conf().defaultProxy()) != 0;
}

QVariant dataDisplayProxy(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    switch (app.proxyId) {
    case App::ProxyIdUnset:
        return isAppProxied(app) ? ProxyListModel::unsetProxyText() : QVariant();
    case App::ProxyIdNone:
        return ProxyListModel::noProxyText();
    case App::ProxyIdDefault:
        return ProxyListModel::defaultProxyText();
    default:
        return confProxyManager()->proxyNameById(app.proxyId);
    }
}

QVariant dataDisplayBind(const App &app, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return confBindManager()->bindNameById(app.bindId);
}

QVariant dataDisplayFilePath(const App &app, int /*role*/)
{
    return app.appOriginPath;
}

QVariant dataDisplayPublisher(const App &app, int /*role*/)
{
    return confPublisherManager()->publisherTextById(app.publisherId);
}

// A wildcard has no file of its own
VirusTotalReport appVirusTotalReport(const App &app)
{
    if (app.isWildcard)
        return {};

    return appInfoCache()->appInfo(app.appPath).virusTotalReport;
}

QVariant dataDisplayVirusTotal(const App &app, int role)
{
    const VirusTotalReport report = appVirusTotalReport(app);

    if (!report.isFileAnswer())
        return {};

    return (role == Qt::ToolTipRole) ? report.fullText() : report.resultText();
}

QVariant dataDisplayNotes(const App &app, int /*role*/)
{
    return app.notes;
}

QVariant dataDisplayCreationTime(const App &app, int /*role*/)
{
    return app.creatTime;
}

using dataDisplay_func = QVariant (*)(const App &app, int role);

static const dataDisplay_func dataDisplay_funcList[] = {
    &dataDisplayName,
    &dataDisplayZones,
    &dataDisplayFilters,
    &dataDisplayRule,
    &dataDisplayGroups,
    &dataDisplayGroup,
    &dataDisplaySpeedLimits,
    &dataDisplayProxy,
    &dataDisplayBind,
    &dataDisplayScheduled,
    &dataDisplayAction,
    &dataDisplayFilePath,
    &dataDisplayPublisher,
    &dataDisplayVirusTotal,
    &dataDisplayNotes,
    &dataDisplayCreationTime,
};
}

AppListModelData::AppListModelData(const App &app, const QModelIndex &index, int role) :
    m_role(role), m_index(index), m_app(app)
{
}

QString AppListModelData::appNameOf(const App &app, const QString &path)
{
    return app.isValid() ? app.appName : appInfoCache()->appName(path);
}

QIcon AppListModelData::appIconOf(const App &app, const QString &path)
{
    return app.isValid() ? AppListModelData(app).appIcon() : appInfoCache()->appIcon(path);
}

QString AppListModelData::appActionIconPath() const
{
    if (app().alerted)
        return ":/icons/error.png";

    const App::Action action = appActualAction(app());

    if (action == App::ActionAllow && app().blockInet)
        return ":/icons/global_telecom_block.png";

    return App::actionIconPaths().value(action);
}

QString AppListModelData::appScheduleIconPath() const
{
    return App::actionIconPaths().value(app().scheduleAction);
}

QColor AppListModelData::appActionColor() const
{
    if (app().killProcess)
        return killProcessColor;

    if (app().blocked)
        return blockColor;

    if (appActualAction(app()) == App::ActionAsk)
        return askColor;

    return allowColor;
}

QVariant AppListModelData::appVirusTotalColor() const
{
    if (!appVirusTotalReport(app()).isFlagged())
        return {};

    return GuiUtil::redTextColor(QGuiApplication::palette());
}

bool AppListModelData::appFileExists() const
{
    return appInfoCache()->appFileExists(app().appPath);
}

QIcon AppListModelData::appIcon() const
{
    const auto iconPath = app().iconPath;
    if (!iconPath.isEmpty()) {
        return appInfoCache()->fileIcon(iconPath);
    }

    if (app().isWildcard) {
        return IconCache::icon(":/icons/coding.png");
    }

    return appInfoCache()->appIcon(app().appPath);
}

QIcon AppListModelData::appZonesIcon() const
{
    return app().hasZone() ? IconCache::icon(":/icons/ip_class.png") : QIcon();
}

QIcon AppListModelData::appFiltersIcon() const
{
    return app().hasFilters() ? IconCache::icon(":/icons/filter.png") : QIcon();
}

QIcon AppListModelData::appRuleIcon() const
{
    return app().hasRule() ? IconCache::icon(":/icons/script.png") : QIcon();
}

QIcon AppListModelData::appGroupsIcon() const
{
    return app().hasGroup() ? IconCache::icon(":/icons/application_double.png") : QIcon();
}

QIcon AppListModelData::appSpeedLimitsIcon() const
{
    return app().hasSpeedLimit() ? IconCache::icon(":/icons/speedometer.png") : QIcon();
}

QIcon AppListModelData::appProxyIcon() const
{
    return isAppProxied(app()) ? IconCache::icon(":/icons/link.png") : QIcon();
}

QIcon AppListModelData::appBindIcon() const
{
    return app().hasBind() ? IconCache::icon(":/icons/network_adapter.png") : QIcon();
}

QIcon AppListModelData::appScheduledIcon() const
{
    if (!app().scheduleTime.isNull()) {
        return IconCache::icon(appScheduleIconPath());
    }

    return {};
}

QIcon AppListModelData::appActionIcon() const
{
    return IconCache::icon(appActionIconPath());
}

QVariant AppListModelData::dataDecorationIcon() const
{
    using appIcon_func = QIcon (AppListModelData::*)() const;

    static const appIcon_func appIcon_funcList[] = {
        &AppListModelData::appIcon, // Name
        &AppListModelData::appZonesIcon, // Zones
        &AppListModelData::appFiltersIcon, // Filters
        &AppListModelData::appRuleIcon, // Rule
        &AppListModelData::appGroupsIcon, // Groups
        nullptr, // Group
        &AppListModelData::appSpeedLimitsIcon, // Speed Limits
        &AppListModelData::appProxyIcon, // Proxy
        &AppListModelData::appBindIcon, // Interface
        &AppListModelData::appScheduledIcon, // Scheduled
        &AppListModelData::appActionIcon, // Action
        nullptr, // File Path
        nullptr, // Publisher
        nullptr, // VirusTotal
        nullptr, // Notes
        nullptr, // Creation Time
    };

    static_assert(std::size(appIcon_funcList) == int(AppListColumn::Count));

    const appIcon_func func = appIcon_funcList[column()];
    if (!func)
        return {};

    return (this->*func)();
}

QVariant AppListModelData::dataForeground() const
{
    switch (AppListColumn(column())) {
    case AppListColumn::Action:
        return appActionColor();
    case AppListColumn::VirusTotal:
        return appVirusTotalColor();
    }

    return {};
}

QVariant AppListModelData::dataFont() const
{
    switch (AppListColumn(column())) {
    case AppListColumn::Name:
        if (!appFileExists()) {
            return GuiUtil::fontStrikeOut();
        }
    }

    return {};
}

QVariant AppListModelData::dataDisplayRow() const
{
    const dataDisplay_func func = dataDisplay_funcList[column()];

    return func(app(), role());
}
