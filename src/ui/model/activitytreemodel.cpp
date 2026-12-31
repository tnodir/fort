#include "activitytreemodel.h"

#include <algorithm>

#include <activity/activitymanager.h>
#include <appinfo/appinfocache.h>
#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <model/connlistmodel.h>
#include <util/conf/filterlinetext.h>
#include <util/dateutil.h>
#include <util/iconcache.h>
#include <util/model/tableitemmodel.h>

#include "activitytreedata.h"

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Program",
    "ProcessId",
    "Parent",
    "Protocol",
    "LocalAddress",
    "LocalPort",
    "RemoteAddress",
    "RemotePort",
    "HostName",
    "Country",
    "Direction",
    "Reason",
    "DownloadSpeed",
    "UploadSpeed",
    "DownloadTotal",
    "UploadTotal",
    "Connections",
    "Time",
};
static_assert(std::size(columnIds) == int(ActivityColumn::Count));

// The reason with its details: changed by the flow's CONN logged again
bool isFlowReasonChanged(const Conn &a, const Conn &b)
{
    return a.terminated != b.terminated || a.inherited != b.inherited || a.reason != b.reason
            || a.zoneId != b.zoneId || a.ruleId != b.ruleId || a.inheritAppPath != b.inheritAppPath;
}

bool isFlowChanged(const ActivityFlowRow &a, const ActivityFlowRow &b)
{
    return a.traf != b.traf || isFlowReasonChanged(a, b) || a.remoteHost != b.remoteHost;
}

}

ActivityTreeModel::ActivityTreeModel(QObject *parent) :
    QAbstractItemModel(parent),
    m_searchTimer(TriggerTimer::SearchInterval),
    m_root(new ActivityGroupNode(ActivityNodeType::Root))
{
    connect(&m_searchTimer, &QTimer::timeout, this, &ActivityTreeModel::applyTextFilter);

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &ActivityTreeModel::refreshNames);
    connect(hostInfoCache(), &HostInfoCache::cacheChanged, this,
            &ActivityTreeModel::refreshHostNames);

    connect(confAppManager(), &ConfAppManager::appsChanged, this, &ActivityTreeModel::reloadApps);
    connect(confAppManager(), &ConfAppManager::appUpdated, this, &ActivityTreeModel::reloadApps);
}

ActivityTreeModel::~ActivityTreeModel() = default;

void ActivityTreeModel::setActive(bool active)
{
    if (m_active == active)
        return;

    m_active = active;

    if (active) {
        connect(activityManager(), &ActivityManager::activityChanged, this,
                &ActivityTreeModel::refresh);

        refresh();
    } else {
        disconnect(activityManager(), &ActivityManager::activityChanged, this,
                &ActivityTreeModel::refresh);

        // The PIDs may be reused till the next read
        m_serviceNames.clear();

        m_history.clear();
    }
}

void ActivityTreeModel::refreshTexts()
{
    emit headerDataChanged(Qt::Horizontal, 0, int(ActivityColumn::Count) - 1);
}

void ActivityTreeModel::setGroupByApps(bool v)
{
    if (m_groupByApps == v)
        return;

    m_groupByApps = v;

    // The rows of the other tree are rebuilt, also by the next activation
    beginResetModel();
    clearNodes();
    endResetModel();

    if (m_active) {
        refresh();
    }
}

void ActivityTreeModel::setAllProcs(bool v)
{
    if (m_allProcs == v)
        return;

    m_allProcs = v;

    if (m_active) {
        refresh();
    }
}

void ActivityTreeModel::setHistoryEnabled(bool v)
{
    if (m_historyEnabled == v)
        return;

    m_historyEnabled = v;

    if (!v) {
        m_history.clear();
    } else if (m_active) {
        refresh();
    }
}

GraphPoints ActivityTreeModel::historyPoints(const QModelIndex &index, qint64 unixTime) const
{
    if (!index.isValid()) {
        return m_history.totalPoints(unixTime);
    }

    const ActivityNode *node = nodeOf(index);

    switch (node->type) {
    case ActivityNodeType::App:
        return m_history.appPoints(static_cast<const ActivityAppNode *>(node)->key, unixTime);
    case ActivityNodeType::Proc:
        return m_history.procPoints(static_cast<const ActivityProcNode *>(node)->row.pid, unixTime);
    case ActivityNodeType::Flow:
        return m_history.flowPoints(
                static_cast<const ActivityFlowNode *>(node)->row.key(), unixTime);
    default:
        return {};
    }
}

void ActivityTreeModel::setTextFilter(const QString &filter)
{
    if (m_textFilter == filter)
        return;

    m_textFilter = filter;

    m_searchTimer.startTrigger();
}

void ActivityTreeModel::applyTextFilter()
{
    m_textMatcher.setFilter(m_textFilter);

    if (m_active) {
        refresh();
    }
}

int ActivityTreeModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(ActivityColumn::Count);
}

int ActivityTreeModel::rowCount(const QModelIndex &parent) const
{
    if (parent.column() > 0)
        return 0;

    const ActivityNode *node = parent.isValid() ? nodeOf(parent) : m_root.get();
    if (node->type == ActivityNodeType::Flow)
        return 0;

    return int(static_cast<const ActivityGroupNode *>(node)->children.size());
}

ActivityNode *ActivityTreeModel::nodeOf(const QModelIndex &index)
{
    return static_cast<ActivityNode *>(index.internalPointer());
}

QModelIndex ActivityTreeModel::indexOfNode(const ActivityNode *node, int column) const
{
    if (!node || node == m_root.get())
        return {};

    return createIndex(node->pos, column, const_cast<ActivityNode *>(node));
}

void ActivityTreeModel::emitColumnsChanged(
        const ActivityNode *node, ActivityColumn first, ActivityColumn last)
{
    emit dataChanged(indexOfNode(node, int(first)), indexOfNode(node, int(last)));
}

QModelIndex ActivityTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    const ActivityNode *node = parent.isValid() ? nodeOf(parent) : m_root.get();
    if (node->type == ActivityNodeType::Flow)
        return {};

    const auto *groupNode = static_cast<const ActivityGroupNode *>(node);
    if (row < 0 || row >= groupNode->children.size())
        return {};

    if (column < 0 || column >= int(ActivityColumn::Count))
        return {};

    return createIndex(row, column, groupNode->children.at(row));
}

QModelIndex ActivityTreeModel::parent(const QModelIndex &child) const
{
    if (!child.isValid())
        return {};

    return indexOfNode(nodeOf(child)->parent);
}

QString ActivityTreeModel::columnName(const ActivityColumn column)
{
    const QStringList columnNames = {
        tr("Program"),
        tr("PID"),
        tr("Parent"),
        tr("Protocol"),
        tr("Local Address"),
        tr("Local Port"),
        tr("Remote Address"),
        tr("Remote Port"),
        tr("Host Name"),
        tr("Country"),
        tr("Direction"),
        tr("Reason"),
        tr("DL Speed"),
        tr("UL Speed"),
        tr("DL Total"),
        tr("UL Total"),
        tr("Connections"),
        tr("Time"),
    };

    return columnNames.value(int(column));
}

bool ActivityTreeModel::isFlowIndex(const QModelIndex &index)
{
    return index.isValid() && nodeOf(index)->type == ActivityNodeType::Flow;
}

bool ActivityTreeModel::isConnIndex(const QModelIndex &index)
{
    return isFlowIndex(index) && !ActivityTreeData::flowRowOf(nodeOf(index)).listen;
}

Conn ActivityTreeModel::flowConnAt(const QModelIndex &index)
{
    return ActivityTreeData::flowConnOf(nodeOf(index));
}

ActivityProcRow ActivityTreeModel::procRowAt(const QModelIndex &index)
{
    if (!index.isValid())
        return {};

    return ActivityTreeData::procRowOf(nodeOf(index));
}

QString ActivityTreeModel::flowsAsFilter(const QModelIndexList &indexes)
{
    QModelIndexList connIndexes;
    std::copy_if(indexes.cbegin(), indexes.cend(), std::back_inserter(connIndexes), isConnIndex);

    return FilterLineText::connsAddressesText(
            connIndexes.size(), [&](int index) { return flowConnAt(connIndexes[index]); });
}

QVariant ActivityTreeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    case Qt::DisplayRole:
        return ActivityTreeData::isIconColumn(section) ? QVariant()
                                                       : columnName(ActivityColumn(section));
    case Qt::ToolTipRole:
        return columnName(ActivityColumn(section));
    case Qt::DecorationRole:
        return headerDataDecoration(section);
    case TableItemModel::ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant ActivityTreeModel::headerDataDecoration(int section) const
{
    switch (ActivityColumn(section)) {
    case ActivityColumn::DownloadSpeed:
    case ActivityColumn::DownloadTotal:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/true));
    case ActivityColumn::UploadSpeed:
    case ActivityColumn::UploadTotal:
        return IconCache::icon(ConnListModel::trafficIconPath(/*inbound=*/false));
    case ActivityColumn::Country:
        return IconCache::icon(ConnListModel::columnIconPath(ConnListColumn::Country));
    case ActivityColumn::Direction:
        return IconCache::icon(ConnListModel::columnIconPath(ConnListColumn::Direction));
    case ActivityColumn::Reason:
        return IconCache::icon(ConnListModel::columnIconPath(ConnListColumn::Reason));
    }

    return {};
}

QVariant ActivityTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const ActivityNode *node = nodeOf(index);
    const int column = index.column();

    if (role == Qt::DisplayRole) {
        return ActivityTreeData::display(node, column);
    }

    if (role == Qt::DecorationRole) {
        return ActivityTreeData::decoration(node, column);
    }

    if (role == Qt::BackgroundRole) {
        return ActivityTreeData::background(node, column);
    }

    if (role == Qt::FontRole) {
        return ActivityTreeData::font(node, column);
    }

    if (role == Qt::ToolTipRole) {
        return ActivityTreeData::toolTip(node, column);
    }

    return {};
}

void ActivityTreeModel::refreshNames()
{
    // The new rows are inserted by the order of the current names
    if (m_sortAppNames.refresh()) {
        resortRows();
        return;
    }

    for (const auto *app : std::as_const(m_apps)) {
        emitColumnsChanged(app, ActivityColumn::Program, ActivityColumn::Program);
    }

    for (const auto *proc : std::as_const(m_procs)) {
        emitColumnsChanged(proc, ActivityColumn::Program, ActivityColumn::Parent);
    }
}

void ActivityTreeModel::refreshHostNames()
{
    for (const auto *flow : std::as_const(m_flows)) {
        if (flow->row.remoteHost.isEmpty()) {
            emitColumnsChanged(flow, ActivityColumn::Program, ActivityColumn::HostName);
        }
    }
}

void ActivityTreeModel::reloadApps()
{
    for (auto *node : std::as_const(m_apps)) {
        if (node->key.appId == 0)
            continue;

        node->app = confAppManager()->appById(node->key.appId);

        emitAppNamesChanged(node);
    }
}

void ActivityTreeModel::emitAppNamesChanged(const ActivityAppNode *node)
{
    emitColumnsChanged(node, ActivityColumn::Program, ActivityColumn::Program);

    // A process is named by the Program's path
    for (const auto *proc : node->children) {
        emitColumnsChanged(proc, ActivityColumn::Program, ActivityColumn::Program);
    }
}

// Sorting

int ActivityTreeModel::compareNodes(const ActivityNode *a, const ActivityNode *b)
{
    if (m_sortColumn < 0 || m_sortColumn >= int(ActivityColumn::Count))
        return 0;

    return ActivityTreeData::compare(a, b, m_sortColumn, m_sortAppNames);
}

bool ActivityTreeModel::lessNode(const ActivityNode *a, const ActivityNode *b)
{
    const int res = compareNodes(a, b);

    if (res != 0) {
        return (m_sortOrder == Qt::AscendingOrder) ? (res < 0) : (res > 0);
    }

    return ActivityTreeData::compareIds(a, b) < 0;
}

int ActivityTreeModel::childInsertRow(const ActivityGroupNode *parent, const ActivityNode *node)
{
    const auto begin = parent->children.cbegin();

    const auto it = std::lower_bound(begin, parent->children.cend(), node,
            [&](const ActivityNode *a, const ActivityNode *b) { return lessNode(a, b); });

    return int(it - begin);
}

namespace {

void renumberRows(ActivityGroupNode *parent, int from = 0)
{
    for (int i = from; i < parent->children.size(); ++i) {
        parent->children.at(i)->pos = i;
    }
}

void attachNode(ActivityGroupNode *parent, ActivityNode *node, int row)
{
    parent->children.insert(row, node);
    node->parent = parent;

    renumberRows(parent, row);
}

void appendNode(ActivityGroupNode *parent, ActivityNode *node)
{
    attachNode(parent, node, int(parent->children.size()));
}

void detachNode(ActivityNode *node)
{
    ActivityGroupNode *parent = node->parent;
    const int row = node->pos;

    parent->children.removeAt(row);

    renumberRows(parent, row);
}

ActivityAppNode *newAppNode(const ActivityAppKey &key, const ActivityTotals &totals)
{
    auto *node = new ActivityAppNode();
    node->key = key;
    node->totals = totals;

    if (key.appId != 0) {
        node->app = confAppManager()->appById(key.appId);
    }

    return node;
}

ActivityProcNode *newProcNode(const ActivityShownProc &proc)
{
    auto *node = new ActivityProcNode();
    node->row = proc.row;
    node->totals = proc.totals;
    return node;
}

ActivityFlowNode *newFlowNode(const ActivityFlowRow &row)
{
    auto *node = new ActivityFlowNode();
    node->row = row;
    return node;
}

}

void ActivityTreeModel::sortChildren(ActivityGroupNode *parent)
{
    std::stable_sort(parent->children.begin(), parent->children.end(),
            [&](const ActivityNode *a, const ActivityNode *b) { return lessNode(a, b); });

    renumberRows(parent);
}

void ActivityTreeModel::sortAllChildren()
{
    sortChildren(m_root.get());

    for (auto *app : std::as_const(m_apps)) {
        sortChildren(app);
    }

    for (auto *proc : std::as_const(m_procs)) {
        sortChildren(proc);
    }
}

void ActivityTreeModel::sort(int column, Qt::SortOrder order)
{
    m_sortColumn = column;
    m_sortOrder = order;

    m_sortAppNames.clear();

    resortRows();
}

void ActivityTreeModel::resortRows()
{
    emit layoutAboutToBeChanged();

    const QModelIndexList oldIndexes = persistentIndexList();

    sortAllChildren();

    QModelIndexList newIndexes;
    newIndexes.reserve(oldIndexes.size());

    for (const QModelIndex &oldIndex : oldIndexes) {
        newIndexes.append(oldIndex.isValid() ? indexOfNode(nodeOf(oldIndex), oldIndex.column())
                                             : QModelIndex());
    }

    changePersistentIndexList(oldIndexes, newIndexes);

    emit layoutChanged();
}

// Synchronization with the DB

void ActivityTreeModel::refresh()
{
    ActivitySnapshot snapshot;
    if (!snapshot.read(m_allProcs))
        return;

    m_serviceNames.fill(snapshot.procs);

    if (m_historyEnabled) {
        m_history.add(snapshot, DateUtil::getUnixTime());
    }

    // The sums are of all the flows of the shown Programs and processes
    ActivityShown shown = ActivityShown::build(snapshot, m_groupByApps);

    if (!m_textMatcher.isEmpty()) {
        snapshot.removeUnmatchedFlows(m_textMatcher);
        shown.removeUnmatchedProcs(snapshot, m_textMatcher);
    }

    if (m_procs.isEmpty()) {
        resetFromSnapshot(snapshot, shown);
    } else {
        applySnapshot(snapshot, shown);
    }
}

void ActivityTreeModel::clearNodes()
{
    qDeleteAll(m_root->children);
    m_root->children.clear();

    m_apps.clear();
    m_procs.clear();
    m_flows.clear();

    m_sortAppNames.clear();
}

ActivityGroupNode *ActivityTreeModel::procParentOf(const ActivityShownProc &proc) const
{
    return m_groupByApps ? m_apps.value(proc.appKey) : m_root.get();
}

void ActivityTreeModel::resetFromSnapshot(
        const ActivitySnapshot &snapshot, const ActivityShown &shown)
{
    beginResetModel();

    clearNodes();

    for (auto it = shown.apps.cbegin(); it != shown.apps.cend(); ++it) {
        auto *node = newAppNode(it.key(), *it);
        m_apps.insert(it.key(), node);
        appendNode(m_root.get(), node);
    }

    for (auto it = shown.procs.cbegin(); it != shown.procs.cend(); ++it) {
        auto *node = newProcNode(*it);
        m_procs.insert(it.key(), node);
        appendNode(procParentOf(*it), node);
    }

    for (const auto &flow : snapshot.flows) {
        auto *node = newFlowNode(flow);
        m_flows.insert(flow.key(), node);
        appendNode(m_procs.value(flow.pid), node);
    }

    sortAllChildren();

    endResetModel();
}

void ActivityTreeModel::applySnapshot(const ActivitySnapshot &snapshot, const ActivityShown &shown)
{
    removeVanishedNodes(m_flows, snapshot.flows);

    // Their flows are removed: a process is shown by any flow of the snapshot
    removeVanishedNodes(m_procs, shown.procs);

    addNewApps(shown);
    addOrMoveProcs(shown);

    // After the processes' moves
    removeVanishedNodes(m_apps, shown.apps);

    syncTotals(shown);
    syncFlows(snapshot);
}

template<class Key, class Node, class Value>
void ActivityTreeModel::removeVanishedNodes(
        QHash<Key, Node *> &nodes, const QHash<Key, Value> &shownValues)
{
    const QList<Key> keys = nodes.keys();
    for (const Key &key : keys) {
        if (shownValues.contains(key))
            continue;

        removeNode(nodes.take(key));
    }
}

void ActivityTreeModel::addNewApps(const ActivityShown &shown)
{
    for (auto it = shown.apps.cbegin(); it != shown.apps.cend(); ++it) {
        if (m_apps.contains(it.key()))
            continue;

        auto *node = newAppNode(it.key(), *it);
        m_apps.insert(it.key(), node);
        insertNode(m_root.get(), node);
    }
}

void ActivityTreeModel::addOrMoveProcs(const ActivityShown &shown)
{
    for (auto it = shown.procs.cbegin(); it != shown.procs.cend(); ++it) {
        auto *parent = procParentOf(*it);
        auto *node = m_procs.value(it.key());

        if (!node) {
            node = newProcNode(*it);
            m_procs.insert(it.key(), node);
            insertNode(parent, node);
            continue;
        }

        // The Program is changed by a new flow's CONN or one logged again
        if (node->parent != parent) {
            moveNode(node, parent);
        }
    }
}

void ActivityTreeModel::syncTotals(const ActivityShown &shown)
{
    for (auto it = shown.apps.cbegin(); it != shown.apps.cend(); ++it) {
        updateTotals(m_apps.value(it.key()), *it);
    }

    for (auto it = shown.procs.cbegin(); it != shown.procs.cend(); ++it) {
        auto *node = m_procs.value(it.key());

        updateProcRow(node, it->row);
        updateTotals(node, it->totals);
    }
}

void ActivityTreeModel::updateProcRow(ActivityProcNode *node, const ActivityProcRow &row)
{
    if (node->row == row)
        return;

    node->row = row;

    emitColumnsChanged(node, ActivityColumn::Program, ActivityColumn::Parent);
}

void ActivityTreeModel::updateTotals(ActivityGroupNode *node, const ActivityTotals &totals)
{
    if (totals == node->totals)
        return;

    node->totals = totals;

    emitColumnsChanged(node, ActivityColumn::DownloadSpeed, ActivityColumn::Connections);
}

void ActivityTreeModel::syncFlows(const ActivitySnapshot &snapshot)
{
    for (const auto &flow : snapshot.flows) {
        if (auto *node = m_flows.value(flow.key())) {
            updateFlow(node, flow);
        } else {
            addFlow(flow);
        }
    }
}

void ActivityTreeModel::updateFlow(ActivityFlowNode *node, const ActivityFlowRow &row)
{
    if (!isFlowChanged(node->row, row))
        return;

    node->row = row;

    // The host name is in the Program's column too
    emitColumnsChanged(node, ActivityColumn::Program, ActivityColumn::UploadTotal);
}

void ActivityTreeModel::addFlow(const ActivityFlowRow &row)
{
    auto *node = newFlowNode(row);

    m_flows.insert(row.key(), node);

    insertNode(m_procs.value(row.pid), node);
}

void ActivityTreeModel::insertNode(ActivityGroupNode *parent, ActivityNode *node)
{
    const int row = childInsertRow(parent, node);

    beginInsertRows(indexOfNode(parent), row, row);

    attachNode(parent, node, row);

    endInsertRows();
}

void ActivityTreeModel::moveNode(ActivityNode *node, ActivityGroupNode *dst)
{
    ActivityGroupNode *src = node->parent;
    const int srcRow = node->pos;
    const int dstRow = childInsertRow(dst, node);

    beginMoveRows(indexOfNode(src), srcRow, srcRow, indexOfNode(dst), dstRow);

    detachNode(node);
    attachNode(dst, node, dstRow);

    endMoveRows();
}

void ActivityTreeModel::removeNode(ActivityNode *node)
{
    const int row = node->pos;

    beginRemoveRows(indexOfNode(node->parent), row, row);

    detachNode(node);

    endRemoveRows();

    delete node;
}
