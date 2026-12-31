#include "proxylistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <proxy/proxymanager.h>
#include <util/dateutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Name",
    "Type",
    "Address",
    "State",
    "ModTime",
};
static_assert(std::size(columnIds) == int(ProxyListColumn::Count));

QString proxyNameOr(quint8 proxyId, const QString &noneText)
{
    return (proxyId != 0) ? confProxyManager()->proxyNameById(proxyId) : noneText;
}

}

ProxyListModel::ProxyListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *ProxyListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void ProxyListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confProxyManager = Fort::dependency<ConfProxyManager>();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confProxyManager, &ConfProxyManager::proxyAdded, this, &TableItemModel::reset);
    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this, &TableItemModel::reset);
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, this, &TableItemModel::refresh);
    connect(confProxyManager, &ConfProxyManager::proxyRenamed, this, &TableItemModel::refresh);

    // The Default Proxy switched
    connect(confManager, &ConfManager::confChanged, this, &ProxyListModel::refreshDefaultProxy);

    // The hosts' lookups
    if (auto proxyManager = Fort::proxyManager()) {
        connect(proxyManager, &ProxyManager::statusChanged, this, &ProxyListModel::refreshStatus);
    }
}

int ProxyListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ProxyListColumn::Count);
}

QVariant ProxyListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return columnName(ProxyListColumn(section));

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant ProxyListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    if (ProxyListColumn(index.column()) == ProxyListColumn::State) {
        return dataState(index, role);
    }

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

void ProxyListModel::refreshDefaultProxy()
{
    const int column = int(ProxyListColumn::Name);

    emitColumnsChanged(column, column, { Qt::DecorationRole, Qt::ToolTipRole });
}

void ProxyListModel::refreshStatus()
{
    emitColumnsChanged(int(ProxyListColumn::Address), int(ProxyListColumn::State));
}

QVariant ProxyListModel::dataDisplay(const QModelIndex &index) const
{
    const auto &proxyRow = proxyRowAt(index.row());
    if (proxyRow.isNull())
        return {};

    switch (ProxyListColumn(index.column())) {
    case ProxyListColumn::Name:
        return QString("%1) %2").arg(QString::number(proxyRow.proxyId), proxyRow.name);
    case ProxyListColumn::Type:
        return Proxy::typeNames().value(proxyRow.type);
    case ProxyListColumn::Address:
        return proxyRow.hostPort();
    case ProxyListColumn::ModTime:
        return proxyRow.modTime;
    default:
        return {};
    }
}

QVariant ProxyListModel::dataToolTip(const QModelIndex &index) const
{
    if (isHostUnresolved(index)) {
        return tr("Host is not resolved");
    }

    if (isDefaultProxy(index)) {
        const bool allPrograms = Fort::conf().defaultProxy().allPrograms;

        return dataDisplay(index).toString() + '\n'
                + (allPrograms ? allProgramsText() : tr("Default Proxy"));
    }

    return dataDisplay(index);
}

QVariant ProxyListModel::dataDecoration(const QModelIndex &index) const
{
    if (isHostUnresolved(index)) {
        return IconCache::icon(":/icons/error.png");
    }

    if (isDefaultProxy(index)) {
        return IconCache::icon(":/icons/link.png");
    }

    return {};
}

QVariant ProxyListModel::dataState(const QModelIndex &index, int role) const
{
    const auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return {};

    const auto &proxyRow = proxyRowAt(index.row());
    if (proxyRow.isNull())
        return {};

    const ProxyRelayProxyState state = proxyManager->status().proxyState(proxyRow.proxyId);

    switch (role) {
    case Qt::DisplayRole:
        return stateText(state);
    case Qt::ToolTipRole:
        return stateToolTip(state);
    case Qt::DecorationRole:
        return (state.failed || state.udpRefused) ? IconCache::icon(":/icons/error.png")
                                                  : QVariant();
    }

    return {};
}

bool ProxyListModel::isDefaultProxy(const QModelIndex &index) const
{
    if (ProxyListColumn(index.column()) != ProxyListColumn::Name)
        return false;

    const quint8 defaultProxyId = Fort::conf().defaultProxy().proxyId;
    if (defaultProxyId == 0)
        return false;

    return proxyRowAt(index.row()).proxyId == defaultProxyId;
}

bool ProxyListModel::isHostUnresolved(const QModelIndex &index) const
{
    if (ProxyListColumn(index.column()) != ProxyListColumn::Address)
        return false;

    const auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return false;

    const auto &proxyRow = proxyRowAt(index.row());

    return proxyManager->status().isHostUnresolved(proxyRow.proxyId);
}

const ProxyRow &ProxyListModel::proxyRowAt(int row) const
{
    updateRowCache(row);

    return m_proxyRow;
}

void ProxyListModel::addProxyItems(
        const std::function<void(const QString &name, int proxyId)> &addItem) const
{
    const int proxiesCount = rowCount();
    for (int row = 0; row < proxiesCount; ++row) {
        const auto &proxyRow = proxyRowAt(row);

        addItem(proxyRow.name, proxyRow.proxyId);
    }
}

QString ProxyListModel::noProxyText()
{
    return tr("No Proxy");
}

QString ProxyListModel::unsetProxyText()
{
    const quint8 proxyId = Fort::conf().defaultProxy().unsetProxyId();

    return tr("Not set (%1)").arg(proxyNameOr(proxyId, noProxyText()));
}

QString ProxyListModel::defaultProxyText()
{
    const quint8 proxyId = Fort::conf().defaultProxy().proxyId;

    return tr("Default (%1)").arg(defaultProxyName(proxyId));
}

QString ProxyListModel::defaultProxyName(quint8 proxyId)
{
    return proxyNameOr(proxyId, tr("Off"));
}

QString ProxyListModel::allProgramsText()
{
    return tr("Default Proxy for All Programs");
}

QString ProxyListModel::allProgramsToolTip()
{
    return tr("The programs without a selected proxy use the Default Proxy, also the ones not in\n"
              "the list, the Windows services and System.\n\n"
              "The DNS queries of Windows (\\SvcHost\\Dnscache) go directly. To send them through\n"
              "the proxy, turn on the DNS Forwarder and the proxy's \"Proxy DNS\" option.\n\n"
              "Only TCP and UDP are proxied: ping and the other protocols to the Internet are "
              "blocked,\n"
              "as is UDP with an HTTP proxy.\n\n"
              "Select \"No Proxy\" for the program of a local proxy, which connects to the "
              "Internet.");
}

QString ProxyListModel::unsupportedText()
{
    return tr("Proxy requires Windows 8 or newer");
}

QString ProxyListModel::errorText(const QString &errorMessage)
{
    return tr("Error: %1").arg(errorMessage);
}

QString ProxyListModel::udpRefusedText()
{
    return tr("UDP is not supported");
}

QString ProxyListModel::udpRefusedHint()
{
    return tr("The proxy refuses UDP: the programs' UDP datagrams are dropped, though their "
              "connections look allowed.\n"
              "Clear \"Proxy UDP\" in the proxy's settings to block them instead.");
}

QString ProxyListModel::countsText(const ProxyRelayProxyState &state)
{
    return tr("TCP: %1, UDP: %2")
            .arg(QString::number(state.tunnelsCount), QString::number(state.udpAssocsCount));
}

QString ProxyListModel::stateText(const ProxyRelayProxyState &state)
{
    if (state.failed) {
        return errorText(state.errorMessage);
    }

    if (state.udpRefused) {
        return udpRefusedText();
    }

    return countsText(state);
}

QString ProxyListModel::stateToolTip(const ProxyRelayProxyState &state)
{
    QStringList lines;

    // Else the error is displayed
    if (!state.failed) {
        lines.append(countsText(state));
    }

    if (state.udpRefused) {
        lines.append(udpRefusedHint());
    }

    if (state.errorTime != 0) {
        const QDateTime errorTime = QDateTime::fromMSecsSinceEpoch(state.errorTime);

        lines.append(tr("Last error at %1: %2")
                        .arg(DateUtil::localeDateTime(errorTime), state.errorMessage));
    }

    return lines.join('\n');
}

QString ProxyListModel::columnName(const ProxyListColumn column)
{
    const QStringList columnNames = {
        tr("Proxy"),
        tr("Type"),
        tr("Address"),
        tr("State"),
        tr("Change Time"),
    };

    return columnNames.value(int(column));
}

bool ProxyListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    return updateProxyRow(sql(), vars, m_proxyRow);
}

bool ProxyListModel::updateProxyRow(
        const QString &sql, const QVariantHash &vars, ProxyRow &proxyRow) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepareRow(stmt))
        return false;

    ConfProxyManager::fillProxy(proxyRow, stmt);

    return true;
}

QString ProxyListModel::sqlBase() const
{
    // The columns of ConfProxyManager::fillProxy()
    return "SELECT"
           "    proxy_id,"
           "    proxy_type,"
           "    proxy_locals,"
           "    filter_localhost,"
           "    proxy_ipv6,"
           "    proxy_udp,"
           "    proxy_dns,"
           "    accept_zones,"
           "    reject_zones,"
           "    name,"
           "    notes,"
           "    host,"
           "    port,"
           "    user_name,"
           "    mod_time"
           "  FROM proxy";
}
