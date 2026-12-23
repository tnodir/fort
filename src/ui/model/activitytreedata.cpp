#include "activitytreedata.h"

#include <QColor>
#include <QIcon>

#include <ws2tcpip.h>

#include <appinfo/appinfocache.h>
#include <appinfo/appnamecache.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <model/applistmodeldata.h>
#include <model/connlistmodel.h>
#include <util/compareutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/formatutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

#include "activitytreemodel.h"

using namespace Fort;

namespace {

struct SpeedLevel
{
    qint64 minSpeed; // bytes per second
    QColor color;
};

// The translucent colors suit both the light and dark themes and the alternating rows
inline constexpr SpeedLevel speedLevels[] = {
    { 10 * 1024 * 1024, QColor(255, 165, 0, 140) },
    { 1024 * 1024, QColor(255, 165, 0, 90) },
    { 100 * 1024, QColor(255, 165, 0, 45) },
};

const ActivityAppNode &appNodeOf(const ActivityNode *node)
{
    return *static_cast<const ActivityAppNode *>(node);
}

const ActivityProcNode &procNodeOf(const ActivityNode *node)
{
    return *static_cast<const ActivityProcNode *>(node);
}

// The Program's first process; empty while its processes aren't inserted yet
const ActivityProcRow &firstProcRowOf(const ActivityAppNode &n)
{
    static const ActivityProcRow emptyRow;

    return n.children.isEmpty() ? emptyRow : procNodeOf(n.children.first()).row;
}

// Display

// A deleted Program is shown by its process
QString appPathOf(const ActivityAppNode &n)
{
    if (!n.key.path.isEmpty()) {
        return n.key.path;
    }

    return firstProcRowOf(n).path;
}

QString appNameOf(const ActivityAppNode &n)
{
    return AppListModelData::appNameOf(n.app, appPathOf(n));
}

QIcon appIconOf(const ActivityAppNode &n)
{
    return AppListModelData::appIconOf(n.app, appPathOf(n));
}

QString nameWithPid(const QString &name, quint32 pid)
{
    const QString pidText = QString::number(pid);

    return name.isEmpty() ? pidText : QString("%1 (%2)").arg(name, pidText);
}

QString nameWithPath(const QString &name, const QString &path)
{
    return path.isEmpty() ? name : name + '\n' + path;
}

// The process of the Program's own exe, not of a wildcard Program's one; a process at the top is
// shown without its Program
bool isAppExeProc(const ActivityProcNode &n)
{
    if (n.parent->type != ActivityNodeType::App)
        return false;

    const auto &appNode = appNodeOf(n.parent);
    const App &app = appNode.app;

    if (!app.isValid()) {
        return n.row.path == appPathOf(appNode);
    }

    return !app.isWildcard && FileUtil::normalizePath(n.row.path) == app.appPath;
}

QString procNameOf(const ActivityProcNode &n)
{
    if (!n.row.serviceNames.isEmpty()) {
        return nameWithPid(n.row.serviceNames, n.row.pid);
    }

    if (isAppExeProc(n)) {
        return ActivityTreeModel::tr("Process %1").arg(n.row.pid);
    }

    return nameWithPid(appInfoCache()->appName(n.row.path), n.row.pid);
}

// The names are of the AppInfoCache or the AppNameCache
template<class Names>
QString parentText(const ActivityProcRow &row, Names &names)
{
    if (row.parentPid == 0)
        return {};

    const QString name = row.parentPath.isEmpty() ? QString() : names.appName(row.parentPath);

    return nameWithPid(name, row.parentPid);
}

// The sorting takes only the cached PTR names: it doesn't look up all the flows' addresses, only
// the shown rows do
QString hostNameOf(const ActivityFlowRow &f, bool cachedOnly = false)
{
    // A listening socket has no remote address
    if (f.listen)
        return {};

    return hostInfoCache()->remoteHostName(f, cachedOnly);
}

bool isPtrHostName(const ActivityFlowRow &f)
{
    return f.remoteHost.isEmpty() && !hostNameOf(f).isEmpty();
}

// The remote host's name or address
QString remoteText(const ActivityFlowRow &f, bool cachedOnly = false)
{
    const QString hostName = hostNameOf(f, cachedOnly);
    if (!hostName.isEmpty())
        return hostName;

    return NetFormatUtil::ipToAddressText(f.remoteIp, f.isIPv6);
}

// The remote host's name or address; the listening socket's local address
QString flowAddressText(const ActivityFlowRow &f, bool cachedOnly = false)
{
    if (f.listen) {
        return NetFormatUtil::ipToAddressText(f.localIp, f.isIPv6);
    }

    return remoteText(f, cachedOnly);
}

quint16 flowPort(const ActivityFlowRow &f)
{
    return f.listen ? f.localPort : f.remotePort;
}

QString flowNameOf(const ActivityFlowRow &f)
{
    const QString name = flowAddressText(f) + ':' + QString::number(flowPort(f));
    if (f.ipProto == IPPROTO_TCP)
        return name;

    return name + " (" + NetUtil::protocolName(f.ipProto) + ')';
}

// A listening socket has no reason
QString reasonTextOf(const ActivityFlowRow &f)
{
    if (f.listen)
        return {};

    return ConnListModel::reasonText(FortConnReason(f.reason));
}

QVariant reasonIconOf(const ActivityFlowRow &f)
{
    if (f.listen)
        return {};

    return IconCache::icon(ConnListModel::reasonIconPath(FortConnReason(f.reason)));
}

QString flowDirectionText(const ActivityFlowRow &f)
{
    if (f.listen) {
        return ActivityTreeModel::tr("Listen");
    }

    return ConnListModel::directionText(f.inbound);
}

QString flowDirectionIconPath(const ActivityFlowRow &f)
{
    if (f.listen)
        return ":/icons/direction_listen.png";

    return ConnListModel::directionIconPath(f.inbound);
}

// The listening sockets follow the inbound flows
int flowDirectionOrder(const ActivityFlowRow &f)
{
    return f.listen ? 2 : int(f.inbound);
}

QVariant flowDecoration(const ActivityFlowRow &f, int column)
{
    switch (ActivityColumn(column)) {
    case ActivityColumn::Program:
    case ActivityColumn::Direction:
        return IconCache::icon(flowDirectionIconPath(f));
    case ActivityColumn::Country:
        return IconCache::icon(ConnListModel::countryIconPath(f));
    case ActivityColumn::Reason:
        return reasonIconOf(f);
    default:
        return {};
    }
}

QString appToolTipPath(const ActivityAppNode &n)
{
    const App &app = n.app;

    return app.isValid() ? app.appOriginPath : appPathOf(n);
}

QString programToolTipPath(const ActivityNode *node)
{
    switch (node->type) {
    case ActivityNodeType::App:
        return appToolTipPath(appNodeOf(node));
    case ActivityNodeType::Proc:
        return procNodeOf(node).row.path;
    default:
        return {};
    }
}

// The row's name with its path
QString nameToolTip(const ActivityNode *node, int column, const QString &path)
{
    return nameWithPath(ActivityTreeData::display(node, column).toString(), path);
}

QVariant procToolTip(const ActivityNode *node, int column)
{
    if (ActivityColumn(column) != ActivityColumn::Parent)
        return {};

    return nameToolTip(node, column, procNodeOf(node).row.parentPath);
}

QString flowReasonToolTip(const ActivityNode *node)
{
    if (ActivityTreeData::flowRowOf(node).listen)
        return {};

    // The inherited Program is compared with the process's path
    return ConnListModel::reasonDetailsText(ActivityTreeData::flowConnOf(node));
}

QVariant flowToolTip(const ActivityNode *node, int column)
{
    switch (ActivityColumn(column)) {
    case ActivityColumn::Country:
        return ConnListModel::countryToolTip(ActivityTreeData::flowRowOf(node));
    case ActivityColumn::Direction:
        return flowDirectionText(ActivityTreeData::flowRowOf(node));
    case ActivityColumn::Reason:
        return flowReasonToolTip(node);
    default:
        return {};
    }
}

QString speedText(qint64 bytesPerSecond)
{
    return (bytesPerSecond == 0) ? QString() : FormatUtil::formatSpeed(bytesPerSecond * 8);
}

QString bytesText(qint64 bytes)
{
    return (bytes == 0) ? QString() : FormatUtil::formatDataSize(bytes);
}

// Background

QVariant speedBackground(qint64 bytesPerSecond)
{
    for (const SpeedLevel &level : speedLevels) {
        if (bytesPerSecond >= level.minSpeed) {
            return level.color;
        }
    }

    return {};
}

// Sort

int compareTexts(const QString &a, const QString &b)
{
    return QString::compare(a, b, Qt::CaseInsensitive);
}

QString appSortNameOf(const ActivityAppNode &n, AppNameCache &appNames)
{
    return n.app.isValid() ? n.app.appName : appNames.appName(appPathOf(n));
}

QString procSortNameOf(const ActivityProcNode &n, AppNameCache &appNames)
{
    const QString &serviceNames = n.row.serviceNames;

    return serviceNames.isEmpty() ? appNames.appName(n.row.path) : serviceNames;
}

QString parentSortText(const ActivityProcNode &n, AppNameCache &appNames)
{
    return parentText(n.row, appNames);
}

template<ip_addr_t Conn::*field>
int compareIps(const ActivityFlowRow &a, const ActivityFlowRow &b)
{
    return NetUtil::compareIps(a.*field, a.isIPv6, b.*field, b.isIPv6);
}

int compareAppKeys(const ActivityAppKey &a, const ActivityAppKey &b)
{
    const int res = CompareUtil::compareValues(a.appId, b.appId);

    return (res != 0) ? res : compareTexts(a.path, b.path);
}

// Columns: a level without a column's function shows nothing in it and is sorted by the id only

using appDisplay_func = QVariant (*)(const ActivityAppNode &);
using procDisplay_func = QVariant (*)(const ActivityProcNode &);
using flowDisplay_func = QVariant (*)(const ActivityFlowRow &);
using appSortText_func = QString (*)(const ActivityAppNode &, AppNameCache &);
using procSortText_func = QString (*)(const ActivityProcNode &, AppNameCache &);
using appCompare_func = int (*)(const ActivityAppNode &, const ActivityAppNode &);
using procCompare_func = int (*)(const ActivityProcNode &, const ActivityProcNode &);
using flowCompare_func = int (*)(const ActivityFlowRow &, const ActivityFlowRow &);

struct ActivityColumnFuncs
{
    appDisplay_func appDisplay = nullptr;
    procDisplay_func procDisplay = nullptr;
    flowDisplay_func flowDisplay = nullptr;
    appSortText_func appSortText = nullptr; // instead of the appCompare
    procSortText_func procSortText = nullptr; // instead of the procCompare
    appCompare_func appCompare = nullptr;
    procCompare_func procCompare = nullptr;
    flowCompare_func flowCompare = nullptr;
};

template<class Func, class T>
QVariant callDisplay(Func func, const T &v)
{
    return func ? func(v) : QVariant();
}

template<class Func, class T>
int callCompare(Func func, const T &a, const T &b)
{
    return func ? func(a, b) : 0;
}

template<class Func, class T>
int compareSortTexts(Func func, const T &a, const T &b, AppNameCache &appNames)
{
    return compareTexts(func(a, appNames), func(b, appNames));
}

const ActivityTraf &trafOf(const ActivityGroupNode &n)
{
    return n.totals.traf;
}

const ActivityTraf &trafOf(const ActivityFlowRow &f)
{
    return f.traf;
}

const ActivityTraf &trafOf(const ActivityNode *node)
{
    return (node->type == ActivityNodeType::Flow)
            ? trafOf(ActivityTreeData::flowRowOf(node))
            : trafOf(*static_cast<const ActivityGroupNode *>(node));
}

template<qint64 ActivityTraf::*field, QString (*text)(qint64), class T>
QVariant trafDisplay(const T &v)
{
    return text(trafOf(v).*field);
}

template<qint64 ActivityTraf::*field, class T>
int trafCompare(const T &a, const T &b)
{
    return CompareUtil::compareValues(trafOf(a).*field, trafOf(b).*field);
}

// A traffic's column of all the levels
template<qint64 ActivityTraf::*field, QString (*text)(qint64)>
constexpr ActivityColumnFuncs trafColumn()
{
    return {
        .appDisplay = &trafDisplay<field, text, ActivityAppNode>,
        .procDisplay = &trafDisplay<field, text, ActivityProcNode>,
        .flowDisplay = &trafDisplay<field, text, ActivityFlowRow>,
        .appCompare = &trafCompare<field, ActivityAppNode>,
        .procCompare = &trafCompare<field, ActivityProcNode>,
        .flowCompare = &trafCompare<field, ActivityFlowRow>,
    };
}

template<class T>
QVariant flowCountDisplay(const T &n)
{
    return n.totals.flowCount;
}

template<class T>
int flowCountCompare(const T &a, const T &b)
{
    return CompareUtil::compareValues(a.totals.flowCount, b.totals.flowCount);
}

const ActivityColumnFuncs columnFuncsList[] = {
    // Program
    {
            .appDisplay = [](const ActivityAppNode &n) -> QVariant { return appNameOf(n); },
            .procDisplay = [](const ActivityProcNode &n) -> QVariant { return procNameOf(n); },
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant { return flowNameOf(f); },
            .appSortText = &appSortNameOf,
            .procSortText = &procSortNameOf,
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        const int res = compareTexts(flowAddressText(a, /*cachedOnly=*/true),
                                flowAddressText(b, /*cachedOnly=*/true));

                        return (res != 0) ? res
                                          : CompareUtil::compareValues(flowPort(a), flowPort(b));
                    },
    },
    // ProcessId
    {
            .procDisplay = [](const ActivityProcNode &n) -> QVariant { return n.row.pid; },
            .procCompare =
                    [](const ActivityProcNode &a, const ActivityProcNode &b) {
                        return CompareUtil::compareValues(a.row.pid, b.row.pid);
                    },
    },
    // Parent
    {
            .procDisplay = [](const ActivityProcNode &n) -> QVariant {
                return parentText(n.row, *appInfoCache());
            },
            .procSortText = &parentSortText,
    },
    // Protocol
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant {
                return NetUtil::protocolName(f.ipProto);
            },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(a.ipProto, b.ipProto);
                    },
    },
    // LocalAddress
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant {
                return NetFormatUtil::ipToText(f.localIp, f.isIPv6);
            },
            .flowCompare = &compareIps<&ActivityFlowRow::localIp>,
    },
    // LocalPort
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant { return f.localPort; },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(a.localPort, b.localPort);
                    },
    },
    // RemoteAddress
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant {
                return NetFormatUtil::ipToText(f.remoteIp, f.isIPv6);
            },
            .flowCompare = &compareIps<&ActivityFlowRow::remoteIp>,
    },
    // RemotePort
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant { return f.remotePort; },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(a.remotePort, b.remotePort);
                    },
    },
    // HostName
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant { return hostNameOf(f); },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return compareTexts(hostNameOf(a, /*cachedOnly=*/true),
                                hostNameOf(b, /*cachedOnly=*/true));
                    },
    },
    // Country
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant {
                return ConnListModel::countryText(f);
            },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(a.country, b.country);
                    },
    },
    // Direction
    {
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(
                                flowDirectionOrder(a), flowDirectionOrder(b));
                    },
    },
    // Reason
    {
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return compareTexts(reasonTextOf(a), reasonTextOf(b));
                    },
    },
    trafColumn<&ActivityTraf::inSpeed, speedText>(), // Download
    trafColumn<&ActivityTraf::outSpeed, speedText>(), // Upload
    trafColumn<&ActivityTraf::inBytes, bytesText>(), // Downloaded
    trafColumn<&ActivityTraf::outBytes, bytesText>(), // Uploaded
    // Connections
    {
            .appDisplay = &flowCountDisplay<ActivityAppNode>,
            .procDisplay = &flowCountDisplay<ActivityProcNode>,
            .appCompare = &flowCountCompare<ActivityAppNode>,
            .procCompare = &flowCountCompare<ActivityProcNode>,
    },
    // Time
    {
            .flowDisplay = [](const ActivityFlowRow &f) -> QVariant {
                return DateUtil::formatTime(f.connTime.toSecsSinceEpoch());
            },
            .flowCompare =
                    [](const ActivityFlowRow &a, const ActivityFlowRow &b) {
                        return CompareUtil::compareValues(a.connTime, b.connTime);
                    },
    },
};

static_assert(std::size(columnFuncsList) == int(ActivityColumn::Count));

}

QVariant ActivityTreeData::display(const ActivityNode *node, int column)
{
    const auto &funcs = columnFuncsList[column];

    switch (node->type) {
    case ActivityNodeType::App:
        return callDisplay(funcs.appDisplay, appNodeOf(node));
    case ActivityNodeType::Proc:
        return callDisplay(funcs.procDisplay, procNodeOf(node));
    case ActivityNodeType::Flow:
        return callDisplay(funcs.flowDisplay, flowRowOf(node));
    default:
        return {};
    }
}

QVariant ActivityTreeData::decoration(const ActivityNode *node, int column)
{
    if (node->type == ActivityNodeType::Flow) {
        return flowDecoration(flowRowOf(node), column);
    }

    if (column != int(ActivityColumn::Program))
        return {};

    switch (node->type) {
    case ActivityNodeType::App:
        return appIconOf(appNodeOf(node));
    case ActivityNodeType::Proc:
        return appInfoCache()->appIcon(procNodeOf(node).row.path);
    default:
        return {};
    }
}

QVariant ActivityTreeData::background(const ActivityNode *node, int column)
{
    switch (ActivityColumn(column)) {
    case ActivityColumn::DownloadSpeed:
        return speedBackground(trafOf(node).inSpeed);
    case ActivityColumn::UploadSpeed:
        return speedBackground(trafOf(node).outSpeed);
    default:
        return {};
    }
}

QVariant ActivityTreeData::font(const ActivityNode *node, int column)
{
    // The Programs, or the processes without the grouping
    if (node->parent->type == ActivityNodeType::Root) {
        return (column == int(ActivityColumn::Program)) ? GuiUtil::fontBold() : QVariant();
    }

    if (node->type != ActivityNodeType::Flow)
        return {};

    // The host name's columns
    if (column != int(ActivityColumn::Program) && column != int(ActivityColumn::HostName))
        return {};

    // The PTR name differs from the asked ones
    return isPtrHostName(flowRowOf(node)) ? GuiUtil::fontItalic() : QVariant();
}

QVariant ActivityTreeData::toolTip(const ActivityNode *node, int column)
{
    if (column == int(ActivityColumn::Program)) {
        return nameToolTip(node, column, programToolTipPath(node));
    }

    switch (node->type) {
    case ActivityNodeType::Proc:
        return procToolTip(node, column);
    case ActivityNodeType::Flow:
        return flowToolTip(node, column);
    default:
        return {};
    }
}

bool ActivityTreeData::isIconColumn(int column)
{
    switch (ActivityColumn(column)) {
    case ActivityColumn::Country:
    case ActivityColumn::Direction:
    case ActivityColumn::Reason:
        return true;
    default:
        return false;
    }
}

int ActivityTreeData::compare(
        const ActivityNode *a, const ActivityNode *b, int column, AppNameCache &appNames)
{
    const auto &funcs = columnFuncsList[column];

    switch (a->type) {
    case ActivityNodeType::App:
        if (funcs.appSortText) {
            return compareSortTexts(funcs.appSortText, appNodeOf(a), appNodeOf(b), appNames);
        }
        return callCompare(funcs.appCompare, appNodeOf(a), appNodeOf(b));
    case ActivityNodeType::Proc:
        if (funcs.procSortText) {
            return compareSortTexts(funcs.procSortText, procNodeOf(a), procNodeOf(b), appNames);
        }
        return callCompare(funcs.procCompare, procNodeOf(a), procNodeOf(b));
    case ActivityNodeType::Flow:
        return callCompare(funcs.flowCompare, flowRowOf(a), flowRowOf(b));
    default:
        return 0;
    }
}

int ActivityTreeData::compareIds(const ActivityNode *a, const ActivityNode *b)
{
    switch (a->type) {
    case ActivityNodeType::App:
        return compareAppKeys(appNodeOf(a).key, appNodeOf(b).key);
    case ActivityNodeType::Proc:
        return CompareUtil::compareValues(procNodeOf(a).row.pid, procNodeOf(b).row.pid);
    case ActivityNodeType::Flow:
        return CompareUtil::compareValues(flowRowOf(a).id, flowRowOf(b).id);
    default:
        return 0;
    }
}

const ActivityFlowRow &ActivityTreeData::flowRowOf(const ActivityNode *node)
{
    return static_cast<const ActivityFlowNode *>(node)->row;
}

Conn ActivityTreeData::flowConnOf(const ActivityNode *node)
{
    Conn conn = flowRowOf(node);
    conn.appPath = procNodeOf(node->parent).row.path;

    return conn;
}

ActivityProcRow ActivityTreeData::procRowOf(const ActivityNode *node)
{
    switch (node->type) {
    case ActivityNodeType::App:
        return firstProcRowOf(appNodeOf(node));
    case ActivityNodeType::Proc:
        return procNodeOf(node).row;
    case ActivityNodeType::Flow:
        return procNodeOf(node->parent).row;
    default:
        return {};
    }
}
