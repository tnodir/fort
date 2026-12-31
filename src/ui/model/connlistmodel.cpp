#include "connlistmodel.h"

#include <QIcon>
#include <QLoggingCategory>

#include <ws2tcpip.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <common/fortconf_conn.h>
#include <common/fortcountry.h>
#include <conf/confappmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confrulemanager.h>
#include <conf/confzonemanager.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <manager/translationmanager.h>
#include <stat/statconnmanager.h>
#include <util/conf/filterlinetext.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/net/actionrange.h>
#include <util/net/countryrange.h>
#include <util/net/netdbutil.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Program",
    "FileName",
    "FilePath",
    "ProcessId",
    "Protocol",
    "LocalHostName",
    "LocalIp",
    "LocalPort",
    "RemoteHostName",
    "RemoteIp",
    "RemotePort",
    "Country",
    "Direction",
    "Action",
    "Reason",
    "Time",
};
static_assert(std::size(columnIds) == int(ConnListColumn::Count));

const QLoggingCategory LC("connListModel");

// The host's name, else its address; the tooltip shows both
QString formatHostName(const QString &hostName, const ip_addr_t ip, bool isIPv6, int role)
{
    if (hostName.isEmpty()) {
        return NetFormatUtil::ipToAddressText(ip, isIPv6);
    }

    if (role != Qt::ToolTipRole)
        return hostName;

    return NetFormatUtil::ipToAddressText(ip, isIPv6) + '\n' + hostName;
}

QString formatPort(const quint16 port, int role)
{
    if (role == Qt::ToolTipRole) {
        return NetUtil::serviceName(port);
    }

    return QString::number(port);
}

// The port's service name, if known; an ICMP type or code isn't a port
QString portServiceText(quint16 port, quint8 ipProto)
{
    if (ipProto != IPPROTO_TCP && ipProto != IPPROTO_UDP) {
        return QString::number(port);
    }

    return NetUtil::serviceName(port).toLower();
}

// Of the path's Program, else of the masks which list the path
QStringList expectedPublisherTexts(const QString &appPath)
{
    const App app = confAppManager()->appByPath(appPath);
    if (app.publisherId != 0) {
        return { confPublisherManager()->publisherTextById(app.publisherId) };
    }

    QStringList list;

    const auto appIds = confPublisherManager()->publisherMaskAppIds(appPath);
    for (const qint64 appId : appIds) {
        list.append(confPublisherManager()->publisherTextById(
                confAppManager()->appById(appId).publisherId));
    }

    list.removeDuplicates();

    return list;
}

bool isProxyBlockedReason(FortConnReason reason)
{
    return reason == FORT_CONN_REASON_PROXY_BLOCKED
            || reason == FORT_CONN_REASON_PROXY_REDIRECT_LOST;
}

ConnListModel::ProxyRoute connProxyRoute(const Conn &conn)
{
    if (conn.proxyOrigin())
        return ConnListModel::ProxyRouteProxied;

    return ConnListModel::directProxyRoute(
            conn.appPath, conn.ipProto, conn.remotePort, conn.localNet);
}

// The removed one is shown by its id
QString nameOrId(const QString &name, int id)
{
    return name.isEmpty() ? QString::number(id) : name;
}

QString actionIconPath(const ConnRow &connRow)
{
    return ActionRange::actionTypeIconPath(
            connRow.blocked ? FORT_RULE_FILTER_ACTION_BLOCK : FORT_RULE_FILTER_ACTION_ALLOW);
}

QVariant dataDisplayAppName(const ConnRow &connRow, int /*role*/)
{
    return appInfoCache()->appName(connRow.appPath);
}

QVariant dataDisplayFileName(const ConnRow &connRow, int /*role*/)
{
    return FileUtil::fileName(connRow.appPath);
}

QVariant dataDisplayFilePath(const ConnRow &connRow, int /*role*/)
{
    return connRow.appPath;
}

QVariant dataDisplayProcessId(const ConnRow &connRow, int /*role*/)
{
    return connRow.pid;
}

QVariant dataDisplayProtocolName(const ConnRow &connRow, int /*role*/)
{
    return NetUtil::protocolName(connRow.ipProto);
}

QVariant dataDisplayLocalHostName(const ConnRow &connRow, int role)
{
    const QString hostName = hostInfoCache()->hostName(connRow.localIp, connRow.isIPv6);

    return formatHostName(hostName, connRow.localIp, connRow.isIPv6, role);
}

QVariant dataDisplayLocalIp(const ConnRow &connRow, int /*role*/)
{
    return NetFormatUtil::ipToAddressText(connRow.localIp, connRow.isIPv6);
}

QVariant dataDisplayLocalPort(const ConnRow &connRow, int role)
{
    return formatPort(connRow.localPort, role);
}

QVariant dataDisplayRemoteHostName(const ConnRow &connRow, int role)
{
    const QString hostName = hostInfoCache()->remoteHostName(connRow);

    return formatHostName(hostName, connRow.remoteIp, connRow.isIPv6, role);
}

QVariant dataDisplayRemoteIp(const ConnRow &connRow, int /*role*/)
{
    return NetFormatUtil::ipToAddressText(connRow.remoteIp, connRow.isIPv6);
}

QVariant dataDisplayRemotePort(const ConnRow &connRow, int role)
{
    return formatPort(connRow.remotePort, role);
}

bool isCountryKnown(const Conn &conn)
{
    return conn.country != 0 && conn.country != FORT_COUNTRY_UNKNOWN;
}

// The local addresses have no country
QString localAreaIconPath(const Conn &conn)
{
    if (isCountryKnown(conn))
        return {};

    if (conn.loopback)
        return ":/icons/computer.png";

    return conn.localNet ? ":/icons/hostname.png" : QString();
}

QString localAreaName(const Conn &conn)
{
    if (isCountryKnown(conn))
        return {};

    if (conn.loopback) {
        return ConnListModel::tr("Loopback");
    }

    return conn.localNet ? ConnListModel::tr("LAN") : QString();
}

QVariant dataDisplayCountry(const ConnRow &connRow, int role)
{
    if (role != Qt::ToolTipRole) {
        return ConnListModel::countryText(connRow);
    }

    return ConnListModel::countryToolTip(connRow);
}

QVariant dataDisplayDirection(const ConnRow &connRow, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return ConnListModel::directionText(connRow.inbound);
}

QVariant dataDisplayAction(const ConnRow &connRow, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return ConnListModel::actionText(connRow.blocked, connRow.dropped);
}

QVariant dataDisplayReason(const ConnRow &connRow, int role)
{
    if (role != Qt::ToolTipRole)
        return {};

    return ConnListModel::reasonDetailsText(connRow);
}

QVariant dataDisplayTime(const ConnRow &connRow, int /*role*/)
{
    return DateUtil::formatTime(connRow.connTime.toSecsSinceEpoch());
}

using dataDisplay_func = QVariant (*)(const ConnRow &connRow, int role);

static const dataDisplay_func dataDisplay_funcList[] = {
    &dataDisplayAppName,
    &dataDisplayFileName,
    &dataDisplayFilePath,
    &dataDisplayProcessId,
    &dataDisplayProtocolName,
    &dataDisplayLocalHostName,
    &dataDisplayLocalIp,
    &dataDisplayLocalPort,
    &dataDisplayRemoteHostName,
    &dataDisplayRemoteIp,
    &dataDisplayRemotePort,
    &dataDisplayCountry,
    &dataDisplayDirection,
    &dataDisplayAction,
    &dataDisplayReason,
    &dataDisplayTime,
};

QVariant dataDisplay(const ConnRow &connRow, ConnListColumn column, int role)
{
    const dataDisplay_func func = dataDisplay_funcList[int(column)];

    return func(connRow, role);
}

QVariant dataDecorationAction(const ConnRow &connRow)
{
    const auto iconPath = actionIconPath(connRow);

    return connRow.alerted ? IconUtil::overlayIcon(iconPath, ":/icons/error.png")
                           : IconCache::icon(iconPath);
}

QVariant dataDecoration(const ConnRow &connRow, ConnListColumn column)
{
    switch (column) {
    case ConnListColumn::Program:
        return appInfoCache()->appIcon(connRow.appPath);
    case ConnListColumn::Country:
        return IconCache::icon(ConnListModel::countryIconPath(connRow));
    case ConnListColumn::Direction:
        return IconCache::icon(ConnListModel::directionIconPath(connRow.inbound));
    case ConnListColumn::Action:
        return dataDecorationAction(connRow);
    case ConnListColumn::Reason:
        return IconCache::icon(ConnListModel::reasonIconPath(FortConnReason(connRow.reason)));
    }

    return {};
}

QVariant dataFont(const ConnRow &connRow, ConnListColumn column)
{
    if (column != ConnListColumn::Program)
        return {};

    if (!appInfoCache()->appFileExists(connRow.appPath)) {
        return GuiUtil::fontStrikeOut();
    }

    return {};
}

}

ConnListModel::ConnListModel(QObject *parent) : TableSqlModel(parent)
{
    setSortColumn(int(ConnListColumn::Time));
    setSortOrder(Qt::DescendingOrder);
}

SqliteDb *ConnListModel::sqliteDb() const
{
    return connManager()->roSqliteDb();
}

void ConnListModel::initialize()
{
    // Before the rows' clearing and reloading
    connect(connManager(), &StatConnManager::connCleared, this, &ConnListModel::idsChanged);
    connect(connManager(), &StatConnManager::connIdsShifted, this, &ConnListModel::idsChanged);

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &ConnListModel::refreshCachedTexts);
    connect(hostInfoCache(), &HostInfoCache::cacheChanged, this,
            &ConnListModel::refreshCachedTexts);
    connect(connManager(), &StatConnManager::connChanged, this, &ConnListModel::updateConnIdRange);
    connect(connManager(), &StatConnManager::connCleared, this, &ConnListModel::clearConnRows);
    connect(connManager(), &StatConnManager::connIdsShifted, this, &ConnListModel::reloadConnRows);
    connect(connManager(), &StatConnManager::connHostsChanged, this,
            &ConnListModel::updateConnHosts);

    updateConnIdRange();
}

int ConnListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ConnListColumn::Count);
}

QVariant ConnListModel::headerData(int section, Qt::Orientation orientation, int role) const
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

QVariant ConnListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const auto &connRow = connRowAt(index.row());
    if (connRow.isNull())
        return {};

    return connData(connRow, ConnListColumn(index.column()), role);
}

QVariant ConnListModel::connData(const ConnRow &connRow, ConnListColumn column, int role)
{
    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(connRow, column, role);

    // Icon
    case Qt::DecorationRole:
        return dataDecoration(connRow, column);

    // Font
    case Qt::FontRole:
        return dataFont(connRow, column);
    }

    return {};
}

QString ConnListModel::recordedHostText(const Conn &conn, int role)
{
    return formatHostName(conn.remoteHost, conn.remoteIp, conn.isIPv6, role);
}

QVariant ConnListModel::headerDataDisplay(int section, int role) const
{
    if (role == Qt::DisplayRole) {
        if (section >= int(ConnListColumn::Country) && section <= int(ConnListColumn::Reason))
            return {};
    }

    return ConnListModel::columnName(ConnListColumn(section), role);
}

QVariant ConnListModel::headerDataDecoration(int section) const
{
    return IconCache::icon(columnIconPath(ConnListColumn(section)));
}

const ConnRow &ConnListModel::connRowAt(int row) const
{
    updateRowCache(row);

    return m_connRow;
}

QString ConnListModel::rowsAsFilter(const QVector<int> &rows) const
{
    return FilterLineText::connsAddressesText(
            rows.size(), [&](int index) -> Conn { return connRowAt(rows[index]); });
}

void ConnListModel::updateConnIdRange()
{
    const qint64 oldIdMin = connIdMin();
    const qint64 oldIdMax = connIdMax();

    qint64 idMin = 0, idMax = 0;
    fillShownConnIdRange(idMin, idMax);

    updateConnRows(oldIdMin, oldIdMax, idMin, idMax);
}

void ConnListModel::clearConnRows()
{
    resetConnRows(0, 0);
}

void ConnListModel::reloadConnRows()
{
    qint64 idMin = 0, idMax = 0;
    fillShownConnIdRange(idMin, idMax);

    resetConnRows(idMin, idMax);
}

void ConnListModel::updateConnHosts(qint64 /*connIdMin*/)
{
    refreshCachedTexts();
}

void ConnListModel::refreshCachedTexts()
{
    refresh();
}

bool ConnListModel::updateTableRow(const QVariantHash & /*vars*/, int row) const
{
    const qint64 connId = connIdByIndex(row);

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql()).vars({ connId }).prepareRow(stmt))
        return false;

    loadConnRow(m_connRow, stmt);

    return true;
}

void ConnListModel::loadConnRow(ConnRow &connRow, const SqliteStmt &stmt) const
{
    fillConnRow(connRow, stmt);
}

void ConnListModel::fillConnRow(ConnRow &connRow, const SqliteStmt &stmt)
{
    connRow.connId = stmt.columnInt64(0);
    connRow.appId = stmt.columnInt64(1);
    connRow.connTime = stmt.columnUnixTime(2);
    connRow.pid = stmt.columnInt(3);
    connRow.reason = stmt.columnInt(4);
    connRow.blocked = stmt.columnBool(5);
    connRow.dropped = stmt.columnBool(6);
    connRow.alerted = stmt.columnBool(7);
    connRow.terminated = stmt.columnBool(8);
    connRow.inherited = stmt.columnBool(9);
    connRow.injected = stmt.columnBool(10);
    connRow.proxied = stmt.columnBool(11);
    connRow.proxyRelay = stmt.columnBool(12);
    connRow.proxyId = stmt.columnInt(13);
    connRow.inbound = stmt.columnBool(14);
    connRow.ipProto = stmt.columnInt(15);
    connRow.localPort = stmt.columnInt(16);
    connRow.remotePort = stmt.columnInt(17);

    const bool isIPv6 = NetDbUtil::columnIsIPv6(stmt, 18);

    connRow.isIPv6 = isIPv6;
    connRow.localIp = NetDbUtil::columnIp(stmt, 18, 20, isIPv6);
    connRow.remoteIp = NetDbUtil::columnIp(stmt, 19, 21, isIPv6);

    connRow.remoteHost = stmt.columnText(22);

    connRow.country = stmt.columnInt(23);

    connRow.zoneId = stmt.columnInt(24);
    connRow.ruleId = stmt.columnInt(25);

    connRow.loopback = stmt.columnBool(26);
    connRow.localNet = stmt.columnBool(27);

    connRow.confAppId = stmt.columnInt64(28);
    connRow.appPath = stmt.columnText(29);
    connRow.inheritConfAppId = stmt.columnInt64(30);
    connRow.inheritAppPath = stmt.columnText(31);
}

StatConnManager *ConnListModel::connManager() const
{
    return statConnManager();
}

void ConnListModel::fillConnIdRange(qint64 &idMin, qint64 &idMax)
{
    StatConnManager::getConnIdRange(sqliteDb(), idMin, idMax);
}

bool ConnListModel::isConnIdRangeOut(
        qint64 oldIdMin, qint64 oldIdMax, qint64 idMin, qint64 idMax) const
{
    const bool isIdMinOut = (idMin < oldIdMin || idMin >= oldIdMax);
    const bool isIdMaxOut = (idMax < oldIdMax || oldIdMax == 0);

    return !(isIdMinOut || isIdMaxOut);
}

qint64 ConnListModel::connIdByIndex(int row) const
{
    return isAscendingOrder() ? (connIdMin() + row) : (connIdMax() - row);
}

void ConnListModel::walkIds(const std::function<bool(int row, qint64 id)> &visit) const
{
    const int count = rowCount();

    for (int row = 0; row < count; ++row) {
        if (!visit(row, connIdByIndex(row)))
            break;
    }
}

void ConnListModel::fillShownConnIdRange(qint64 &idMin, qint64 &idMax)
{
    fillConnIdRange(idMin, idMax);

    const int limit = shownConnsLimit();
    if (limit > 0) {
        idMin = qMax(idMin, idMax - limit + 1);
    }
}

int ConnListModel::connIdCount() const
{
    return connIdMax() <= 0 ? 0 : int(connIdMax() - connIdMin()) + 1;
}

int ConnListModel::doSqlCount() const
{
    return connIdCount();
}

QString ConnListModel::sqlBase() const
{
    return "SELECT"
           "    t.conn_id,"
           "    t.app_id,"
           "    t.conn_time,"
           "    t.process_id,"
           "    t.reason,"
           "    t.blocked,"
           "    t.dropped,"
           "    t.alerted,"
           "    t.terminated,"
           "    t.inherited,"
           "    t.injected,"
           "    t.proxied,"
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
           "    t.loopback,"
           "    t.local_net,"
           "    a.conf_app_id,"
           "    a.path,"
           "    ia.conf_app_id,"
           "    ia.path"
            + sqlExtraColumns()
            + "  FROM conn t"
              "    JOIN app a ON a.app_id = t.app_id"
              "    LEFT JOIN app ia ON ia.app_id = t.inherit_app_id";
}

QString ConnListModel::sqlWhere() const
{
    return " WHERE t.conn_id = ?1";
}

QString ConnListModel::sqlLimitOffset() const
{
    return QString();
}

void ConnListModel::updateConnRows(qint64 oldIdMin, qint64 oldIdMax, qint64 idMin, qint64 idMax)
{
    if (idMin == oldIdMin && idMax == oldIdMax)
        return;

    if (!isConnIdRangeOut(oldIdMin, oldIdMax, idMin, idMax)) {
        resetConnRows(idMin, idMax);
        return;
    }

    const int removedCount = idMin - oldIdMin;
    if (removedCount > 0) {
        removeConnRows(idMin, removedCount);
    }

    const int addedCount = idMax - oldIdMax;
    if (addedCount > 0) {
        insertConnRows(idMax, addedCount);
    }
}

void ConnListModel::resetConnRows(qint64 idMin, qint64 idMax)
{
    setConnIdMin(idMin);
    setConnIdMax(idMax);

    reset();
}

void ConnListModel::removeConnRows(qint64 idMin, int count)
{
    /* The oldest rows are at the bottom in descending order */
    const int first = isAscendingOrder() ? 0 : (connIdCount() - count);

    beginRemoveRows({}, first, first + count - 1);
    m_connIdMin = idMin;
    invalidateRowCache();
    endRemoveRows();
}

void ConnListModel::insertConnRows(qint64 idMax, int count)
{
    /* The newest rows are at the top in descending order */
    const int first = isAscendingOrder() ? connIdCount() : 0;

    beginInsertRows({}, first, first + count - 1);
    m_connIdMax = idMax;
    invalidateRowCache();
    endInsertRows();
}

QString ConnListModel::reasonText(FortConnReason reason)
{
    static const char *const reasonTexts[] = {
        QT_TR_NOOP("Blocked Internet address"),
        QT_TR_NOOP("Existing connection"),
        QT_TR_NOOP("Program"),
        QT_TR_NOOP("Disabled Group"),
        QT_TR_NOOP("Filter Mode"),
        QT_TR_NOOP("Block Internet"),
        QT_TR_NOOP("Zone"),
        QT_TR_NOOP("Rule"),
        QT_TR_NOOP("Global Rule before App Rules"),
        QT_TR_NOOP("Global Rule after App Rules"),
        QT_TR_NOOP("\"Ask to Connect\" limit reached"),
        QT_TR_NOOP("Block Inbound"),
        QT_TR_NOOP("Program's Network Filter"),
        QT_TR_NOOP("Block Outbound"),
        QT_TR_NOOP("Paused by \"Ask to Connect\""),
        QT_TR_NOOP("Allowed once by \"Ask to Connect\""),
        QT_TR_NOOP("Blocked by \"Ask to Connect\""),
        QT_TR_NOOP("Process allowed by \"Ask to Connect\""),
        QT_TR_NOOP("Allowed Internet address"),
        QT_TR_NOOP("DNS Forwarder"),
        QT_TR_NOOP("Block DNS port"),
        QT_TR_NOOP("Block DNS over TLS port"),
        QT_TR_NOOP("Blocked by \"Ask to Connect\" timeout"),
        QT_TR_NOOP("Proxy"),
        QT_TR_NOOP("Not proxied"),
        QT_TR_NOOP("Proxy relay of unknown program"),
        QT_TR_NOOP("Not bound to its interface"),
        QT_TR_NOOP("Proxy redirect lost by Windows"),
        QT_TR_NOOP("Query to the DNS Forwarder"),
        QT_TR_NOOP("Block LAN"),
        QT_TR_NOOP("Program's publisher mismatch"),
        QT_TR_NOOP("Program's file changed"),
        QT_TR_NOOP("Program's file unverified"),
        QT_TR_NOOP("Paused till the process's file is checked"),
    };
    static_assert(
            std::size(reasonTexts) == FORT_CONN_REASON_COUNT - FORT_CONN_REASON_IP_BLOCK_INET);

    if (reason >= FORT_CONN_REASON_IP_BLOCK_INET && reason < FORT_CONN_REASON_COUNT) {
        const int index = reason - FORT_CONN_REASON_IP_BLOCK_INET;
        return tr(reasonTexts[index]);
    }

    return tr("Unknown");
}

QString ConnListModel::reasonIconPath(FortConnReason reason)
{
    static const char *const reasonIcons[] = {
        ":/icons/ip_block.png",
        ":/icons/arrow_refresh_small.png",
        ":/icons/application.png",
        ":/icons/application_double.png",
        ":/icons/lightbulb.png",
        ":/icons/global_telecom_block.png",
        ":/icons/ip_class.png",
        ":/icons/script.png",
        ":/icons/script_code.png",
        ":/icons/script_code_red.png",
        ":/icons/ask.png",
        ":/icons/ip_block.png",
        ":/icons/filter.png",
        ":/icons/ip_block.png",
        ":/icons/ask.png",
        ":/icons/ask.png",
        ":/icons/ask.png",
        ":/icons/ask.png",
        ":/icons/global_telecom.png",
        ":/icons/fort.png",
        ":/icons/dns.png",
        ":/icons/lock.png",
        ":/icons/ask.png",
        ":/icons/link.png",
        ":/icons/disconnect.png",
        ":/icons/error.png",
        ":/icons/disconnect.png",
        ":/icons/disconnect.png",
        ":/icons/server_components.png",
        ":/icons/hostname_block.png",
        ":/icons/error.png",
        ":/icons/pencil.png",
        ":/icons/help.png",
        ":/icons/time.png",
    };
    static_assert(
            std::size(reasonIcons) == FORT_CONN_REASON_COUNT - FORT_CONN_REASON_IP_BLOCK_INET);

    if (reason >= FORT_CONN_REASON_IP_BLOCK_INET && reason < FORT_CONN_REASON_COUNT) {
        const int index = reason - FORT_CONN_REASON_IP_BLOCK_INET;
        return reasonIcons[index];
    }

    return ":/icons/info_rhombus.png";
}

QString ConnListModel::reasonDetailsText(const Conn &conn)
{
    QStringList list = { reasonCauseText(conn) };

    if (conn.ruleId != 0) {
        const QString ruleName =
                nameOrId(confRuleManager()->ruleNameById(conn.ruleId), conn.ruleId);

        list << tr("Rule: %1").arg(ruleName);
    }

    if (conn.terminated) {
        list << terminatedText();
    }

    if (conn.zoneId != 0) {
        const QString zoneName =
                nameOrId(confZoneManager()->zoneNameById(conn.zoneId), conn.zoneId);

        list << tr("Zone: %1").arg(zoneName);
    }

    if (conn.loopback) {
        list << tr("Loopback");
    }

    if (conn.inherited) {
        list << inheritedText(conn);
    }

    if (conn.injected) {
        list << injectedText();
    }

    if (conn.proxyId != 0) {
        list << proxyText(conn.proxyId, connProxyRoute(conn), FortConnReason(conn.reason));
    }

    return list.join('\n');
}

// The reason with its cause on the next line
QString ConnListModel::reasonCauseText(const Conn &conn)
{
    const auto reason = FortConnReason(conn.reason);
    const QString text = reasonText(reason);

    QString cause = proxyBlockedText(reason, conn.ipProto, conn.remotePort, conn.isIPv6);
    if (reason == FORT_CONN_REASON_BIND_BLOCKED) {
        cause = bindBlockedText(conn.inbound, conn.ipProto);
    }

    if (cause.isEmpty()) {
        // The inherited Program's publisher is expected
        const bool inherited = !conn.inheritAppPath.isEmpty();

        cause = appFileCauseText(reason, inherited ? conn.inheritAppPath : conn.appPath);
    }

    if (cause.isEmpty())
        return text;

    return text + '\n' + cause;
}

QString ConnListModel::terminatedText()
{
    return tr("Terminating Rule");
}

QString ConnListModel::inheritedText(const Conn &conn)
{
    const QString &inheritAppPath = conn.inheritAppPath;

    // A child process of the same program inherits its own path
    if (inheritAppPath.isEmpty() || inheritAppPath == conn.appPath) {
        return tr("Inherited");
    }

    return tr("Inherited from: %1").arg(inheritAppPath);
}

QString ConnListModel::injectedText()
{
    return tr("Injected Packets");
}

// The connection's proxy, else the App's one which skips it
QString ConnListModel::proxyText(quint8 proxyId, ProxyRoute route, FortConnReason reason)
{
    const QString proxyName = nameOrId(confProxyManager()->proxyNameById(proxyId), proxyId);

    if (route == ProxyRouteProxied || isProxyBlockedReason(reason)) {
        return tr("Proxy: %1").arg(proxyName);
    }

    if (route == ProxyRouteDirectDns) {
        return tr("Direct, as a DNS Client's query, not through Proxy: %1").arg(proxyName);
    }

    return tr("Direct, by the networks or Zones of Proxy: %1").arg(proxyName);
}

ConnListModel::ProxyRoute ConnListModel::directProxyRoute(
        const QString &appPath, quint8 ipProto, quint16 remotePort, bool localNet)
{
    if (localNet || ipProto != NetUtil::ProtoUdp)
        return ProxyRouteDirect;

    const bool isDnsQuery = remotePort == FORT_CONF_DNS_PORT
            && appPath.compare(FileUtil::svcHostServicePath("Dnscache"), Qt::CaseInsensitive) == 0;

    return isDnsQuery ? ProxyRouteDirectDns : ProxyRouteDirect;
}

QString ConnListModel::proxyBlockedText(
        FortConnReason reason, quint8 ipProto, quint16 remotePort, bool isIPv6)
{
    if (reason == FORT_CONN_REASON_PROXY_REDIRECT_LOST) {
        return tr("A Windows 10 bug: UDP from sockets connected by connect() can't be proxied, "
                  "so it's blocked");
    }

    if (reason != FORT_CONN_REASON_PROXY_BLOCKED)
        return {};

    if (ipProto == NetUtil::ProtoTcp) {
        return proxyBlockedIPv6Text(isIPv6)
                + tr("E.g. the program's proxy was changed, removed or disabled, redirected by "
                     "another program, the proxy relay isn't listening or the driver's redirect "
                     "failed (see the System event log)");
    }

    if (ipProto != NetUtil::ProtoUdp) {
        return tr("Only TCP and UDP are proxied: the other protocols (e.g. ICMP) are blocked, "
                  "except to the LAN addresses with the \"Proxy local addresses\" option off");
    }

    if (remotePort == FORT_CONF_HTTPS_PORT) {
        return tr("QUIC isn't proxied: the browsers fall back to TCP");
    }

    return proxyBlockedIPv6Text(isIPv6)
            + tr("UDP isn't proxied by an HTTP proxy or with the \"Proxy UDP\" option off; "
                 "otherwise e.g. the program's proxy was changed, removed or disabled, too many "
                 "new UDP connections, redirected by another program, the proxy relay isn't "
                 "listening or the driver's redirect failed (see the System event log)");
}

// The IPv6 connection's cause on its own line, before the others
QString ConnListModel::proxyBlockedIPv6Text(bool isIPv6)
{
    if (!isIPv6)
        return {};

    return tr("IPv6 isn't proxied with the \"Proxy IPv6\" option off") + '\n';
}

QString ConnListModel::bindBlockedText(bool inbound, quint8 ipProto)
{
    if (inbound) {
        return tr("E.g. the connection came to the address of another interface, the program's\n"
                  "interface isn't connected or has no address of the IP version");
    }

    if (ipProto == NetUtil::ProtoTcp) {
        return tr("E.g. the program's interface isn't connected, has no address of the IP version\n"
                  "or the connection was opened before its address was changed");
    }

    if (ipProto == NetUtil::ProtoUdp) {
        return tr(
                "E.g. the program's interface isn't connected, has no address of the IP version,\n"
                "its \"Bind UDP\" option is off or the program's socket was opened\n"
                "before the interface was set: restart the program");
    }

    return tr("Only TCP and UDP are bound: the other protocols (e.g. ICMP) are blocked");
}

QString ConnListModel::appFileCauseText(FortConnReason reason, const QString &appPath)
{
    if (reason == FORT_CONN_REASON_APP_FILE_CHANGED) {
        return tr("Accept the file's change in the Program's window to allow it");
    }

    if (reason == FORT_CONN_REASON_APP_FILE_UNVERIFIED) {
        return tr("The process's file can't be verified: it's open for writing, replaced, not"
                  " readable by the Service, its signature can't be checked or its check timed out")
                + '\n' + tr("Restart the program to check its file again");
    }

    if (reason != FORT_CONN_REASON_APP_PUBLISHER_MISMATCH)
        return {};

    const QStringList publisherTexts = expectedPublisherTexts(appPath);

    const QString expectedText = publisherTexts.isEmpty()
            ? QString()
            : tr("Expected publisher: %1").arg(publisherTexts.join(", ")) + '\n';

    // The connection's file may be replaced since: its signature isn't known
    return expectedText
            + tr("The file isn't signed, is signed by another publisher or by the same one with"
                 " another root certificate");
}

QString ConnListModel::countryIconPath(const Conn &conn)
{
    const QString areaIconPath = localAreaIconPath(conn);
    if (!areaIconPath.isEmpty())
        return areaIconPath;

    return CountryRange::countryIconPath(conn.country);
}

QString ConnListModel::countryText(const Conn &conn)
{
    if (!countryIconPath(conn).isEmpty())
        return {};

    return CountryRange::codeText(conn.country);
}

QString ConnListModel::countryToolTip(const Conn &conn)
{
    const QString areaName = localAreaName(conn);
    if (!areaName.isEmpty())
        return areaName;

    const QString code = CountryRange::codeText(conn.country);

    const QString name = CountryRange::countryName(conn.country);
    if (name.isEmpty())
        return code;

    return code + ' ' + QChar(0x2014) + ' ' + name;
}

QString ConnListModel::addressPortText(const QString &address, quint16 port, quint8 ipProto)
{
    const QString text = address + ':' + portServiceText(port, ipProto);
    if (ipProto == IPPROTO_TCP)
        return text;

    return text + " (" + NetUtil::protocolName(ipProto) + ')';
}

QString ConnListModel::directionText(bool inbound)
{
    return inbound ? tr("In") : tr("Out");
}

QString ConnListModel::directionIconPath(bool inbound)
{
    return inbound ? ":/icons/direction_in.png" : ":/icons/direction_out.png";
}

QString ConnListModel::trafficIconPath(bool inbound)
{
    return inbound ? ":/icons/bullet_green_down.png" : ":/icons/bullet_blue_up.png";
}

QString ConnListModel::actionText(bool blocked, bool dropped)
{
    if (!blocked)
        return tr("Allowed");

    return dropped ? tr("Dropped") : tr("Blocked");
}

QString ConnListModel::columnName(const ConnListColumn column, int role)
{
    static QStringList g_columnTooltips;
    static QStringList g_columnNames;
    static int g_language = -1;

    const int language = translationManager()->language();
    if (g_language != language) {
        g_language = language;

        g_columnTooltips = {
            QString(),
            QString(),
            QString(),
            tr("Process ID"),
        };

        g_columnNames = {
            tr("Program"),
            tr("File Name"),
            tr("File Path"),
            "PID",
            tr("Protocol"),
            tr("Local Host Name"),
            tr("Local IP"),
            tr("Local Port"),
            tr("Remote Host Name"),
            tr("Remote IP"),
            tr("Remote Port"),
            tr("Country"),
            tr("Direction"),
            tr("Action"),
            tr("Reason"),
            tr("Time"),
        };
    }

    const int col = int(column);

    if (role == Qt::ToolTipRole) {
        const QString text = g_columnTooltips.value(col);
        if (!text.isEmpty())
            return text;
    }

    return g_columnNames.value(col);
}

QString ConnListModel::columnIconPath(const ConnListColumn column)
{
    switch (column) {
    case ConnListColumn::Country:
        return ":/icons/planet.png";
    case ConnListColumn::Direction:
        return ":/icons/direction_in_out.png";
    case ConnListColumn::Action:
        return ":/icons/road_sign.png";
    case ConnListColumn::Reason:
        return ":/icons/info_rhombus.png";
    }

    return {};
}
