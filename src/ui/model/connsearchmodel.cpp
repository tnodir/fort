#include "connsearchmodel.h"

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitestmt.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <stat/statsql.h>

#include "conntextmatcher.h"

using namespace Fort;

ConnSearchModel::ConnSearchModel(QObject *parent) :
    ConnListModel(parent), m_searchTimer(TriggerTimer::SearchInterval)
{
    connect(&m_searchTimer, &QTimer::timeout, this, &ConnSearchModel::updateSearch);

    setupScanTimer();
}

bool ConnSearchModel::isFoundConnsMax() const
{
    return m_appliedConnsLimit <= 0 && m_connRows.size() >= foundConnsMax;
}

void ConnSearchModel::setTextFilter(const QString &filter)
{
    if (m_textFilter == filter)
        return;

    m_textFilter = filter;

    updateSearchLater();
}

void ConnSearchModel::setConnFilter(const ConnListFilter &filter)
{
    if (m_connFilter == filter)
        return;

    m_connFilter = filter;

    updateSearchLater();
}

void ConnSearchModel::setConnsLimit(int v)
{
    if (m_connsLimit == v)
        return;

    m_connsLimit = v;

    updateSearchLater();
}

void ConnSearchModel::changeSort(int column, Qt::SortOrder order)
{
    const bool wasSearching = isSearching();
    const QVector<int> oldIndexes = wasSearching ? connRowIndexes() : QVector<int>();

    if (column != sortColumn()) {
        m_rowComparator.clear();
    }

    setSortColumn(column);
    setSortOrder(order);

    if (isSearching() != wasSearching) {
        reloadConnRows();
    } else if (wasSearching) {
        resortConnRows(oldIndexes);
    } else {
        reset();
    }
}

void ConnSearchModel::updateSearchLater()
{
    m_searchTimer.startTrigger();
}

void ConnSearchModel::refreshAppGroups()
{
    if (m_connFilter.groupFilter().isEmpty())
        return;

    if (loadAppGroups()) {
        updateSearchLater();
    }
}

void ConnSearchModel::updateConnIdRange()
{
    if (!isSearching()) {
        ConnListModel::updateConnIdRange();
        return;
    }

    qint64 idMin = 0, idMax = 0;
    fillConnIdRange(idMin, idMax);

    /* The removed old connections */
    removeConnRowsBefore(idMin);

    appendConnRows(m_lastConnId);
}

void ConnSearchModel::clearConnRows()
{
    if (!isSearching()) {
        ConnListModel::clearConnRows();
        return;
    }

    stopScan();

    /* The conn_id-s are reused after the table's clearing */
    removeConnRowsAt(0, m_connRows.size());
    m_appPaths.clear();
    m_rowComparator.clear();
    m_lastConnId = 0;
}

void ConnSearchModel::reloadConnRows()
{
    stopScan();

    m_connRows.clear();
    m_sortedIndexes.clear();
    m_appPaths.clear();
    m_rowComparator.clear();
    m_lastConnId = 0;

    if (!isSearching()) {
        ConnListModel::reloadConnRows();
        return;
    }

    startSearch();
}

void ConnSearchModel::updateConnHosts(qint64 connIdMin)
{
    if (isSearching()) {
        loadConnHosts(m_connRows, connIdMin);

        // The rows' order by the host names may change
        if (ConnListColumn(sortColumn()) == ConnListColumn::RemoteHostName) {
            resortConnRows();
            return;
        }
    }

    ConnListModel::updateConnHosts(connIdMin);
}

void ConnSearchModel::refreshCachedTexts()
{
    // The rows' order by the names may change
    if (isSorting() && m_rowComparator.refreshNames()) {
        resortConnRows();
        return;
    }

    ConnListModel::refreshCachedTexts();
}

bool ConnSearchModel::updateTableRow(const QVariantHash &vars, int row) const
{
    if (!isSearching())
        return ConnListModel::updateTableRow(vars, row);

    if (row < 0 || row >= shownConnRowsCount())
        return false;

    connRow() = m_connRows[connRowIndex(row)];

    return true;
}

qint64 ConnSearchModel::connIdByIndex(int row) const
{
    if (!isSearching()) {
        return ConnListModel::connIdByIndex(row);
    }

    return m_connRows[connRowIndex(row)].connId;
}

int ConnSearchModel::doSqlCount() const
{
    return isSearching() ? shownConnRowsCount() : ConnListModel::doSqlCount();
}

void ConnSearchModel::updateSearch()
{
    applyFilters();

    reloadConnRows();
}

void ConnSearchModel::startSearch()
{
    qint64 idMin = 0, idMax = 0;
    fillConnIdRange(idMin, idMax);

    /* The new connections are appended after the scanned ones */
    m_lastConnId = idMax;

    // Before the reset: the rows are loading already
    startScan(idMax + 1);

    reset();
}

const ConnApp *ConnSearchModel::searchApp() const
{
    const ConnApp &app = m_appliedConnFilter.app();

    return app.isNull() ? nullptr : &app;
}

QString ConnSearchModel::sqlSearchConds() const
{
    if (!searchApp())
        return {};

    return " AND (a.conf_app_id = ?3 OR a.path = ?4"
           "   OR ia.conf_app_id = ?3 OR ia.path = ?4)";
}

void ConnSearchModel::fillSearchVars(QVariantList &vars) const
{
    const ConnApp *app = searchApp();
    if (!app)
        return;

    vars << DbVar::nullable(app->confAppId) << DbVar::nullable(app->appPath);
}

void ConnSearchModel::setupScanTimer()
{
    m_scanTimer.setInterval(0);

    connect(&m_scanTimer, &QTimer::timeout, this, &ConnSearchModel::scanConnRows);
}

void ConnSearchModel::startScan(qint64 connIdTo)
{
    m_scanConnId = connIdTo;

    m_scanTimer.start();

    emit scanningChanged();
}

void ConnSearchModel::stopScan()
{
    if (!m_scanTimer.isActive())
        return;

    m_scanTimer.stop();

    emit scanningChanged();
}

void ConnSearchModel::scanConnRows()
{
    QVector<ConnRow> connRows;
    loadConnRowsBefore(m_scanConnId, connRows);

    if (!connRows.isEmpty()) {
        m_scanConnId = connRows.constFirst().connId;
    }

    prependMatchedConnRows(connRows);

    /* The oldest connection is scanned */
    const bool isScanned = (connRows.size() < connsBatchCount);

    if (isScanned || m_connRows.size() >= foundConnsLimit()) {
        stopScan();

        emit rowsLoaded();
    }
}

int ConnSearchModel::foundConnsLimit() const
{
    return (m_appliedConnsLimit > 0) ? m_appliedConnsLimit : foundConnsMax;
}

void ConnSearchModel::applyFilters()
{
    m_textMatcher.setFilter(m_textFilter);
    m_appliedConnFilter = m_connFilter;
    m_appliedConnsLimit = m_connsLimit;

    if (!m_appliedConnFilter.groupFilter().isEmpty()) {
        if (!m_appGroupsLoaded) {
            loadAppGroups();
        }
    } else {
        clearAppGroups();
    }
}

bool ConnSearchModel::loadAppGroups()
{
    QHash<qint64, quint32> appGroupsById;
    QHash<QString, quint32> appGroupsByPath;

    confAppManager()->walkApps([&](App &app) {
        if (app.groups == 0)
            return true;

        appGroupsById.insert(app.appId, app.groups);
        if (!app.isWildcard && !app.appPath.isEmpty()) {
            appGroupsByPath.insert(app.appPath, app.groups);
        }
        return true;
    });

    const bool changed = (m_appGroupsById != appGroupsById)
            || (m_appGroupsByPath != appGroupsByPath);

    if (m_appGroupsLoaded && !changed)
        return false;

    m_appGroupsById = std::move(appGroupsById);
    m_appGroupsByPath = std::move(appGroupsByPath);
    m_appGroupsLoaded = true;

    return true;
}

void ConnSearchModel::clearAppGroups()
{
    m_appGroupsById.clear();
    m_appGroupsByPath.clear();
    m_appGroupsLoaded = false;
}

quint32 ConnSearchModel::appGroups(const ConnRow &connRow) const
{
    const bool hasInherit = (connRow.inheritConfAppId != 0 || !connRow.inheritAppPath.isEmpty());
    const quint32 confAppId = hasInherit ? connRow.inheritConfAppId : connRow.confAppId;
    const QString &appPath = hasInherit ? connRow.inheritAppPath : connRow.appPath;

    if (confAppId != 0) {
        const auto it = m_appGroupsById.constFind(confAppId);
        if (it != m_appGroupsById.constEnd())
            return it.value();
    }

    return m_appGroupsByPath.value(appPath, 0);
}

bool ConnSearchModel::isConnMatched(const ConnRow &connRow, ConnTextMatcher &textMatcher) const
{
    if (!m_appliedConnFilter.isMatched(connRow))
        return false;

    const GroupFilter &groupFilter = m_appliedConnFilter.groupFilter();
    if (!groupFilter.isEmpty() && !groupFilter.isMatched(appGroups(connRow)))
        return false;

    return textMatcher.isConnMatched(connRow);
}

QVector<ConnRow> ConnSearchModel::matchedConnRows(const QVector<ConnRow> &connRows) const
{
    if (!isFiltering())
        return connRows;

    QVector<ConnRow> matchedRows;
    ConnTextMatcher textMatcher(m_textMatcher);

    for (const auto &connRow : connRows) {
        if (isConnMatched(connRow, textMatcher)) {
            matchedRows.append(connRow);
        }
    }

    return matchedRows;
}

void ConnSearchModel::setConnRows(const QVector<ConnRow> &connRows)
{
    m_connRows = connRows;
    sortConnRows();

    reset();
}

void ConnSearchModel::removeConnRowsBefore(qint64 idMin)
{
    const auto it = std::lower_bound(m_connRows.cbegin(), m_connRows.cend(), idMin,
            [](const ConnRow &connRow, qint64 connId) { return connRow.connId < connId; });

    removeConnRowsAt(0, int(it - m_connRows.cbegin()));
}

void ConnSearchModel::removeConnRowsAt(int index, int count)
{
    if (count <= 0)
        return;

    if (isSorting()) {
        removeConnRowsSorted(index, count);
        return;
    }

    const int first = isAscendingOrder() ? index : (m_connRows.size() - index - count);

    beginRemoveRows({}, first, first + count - 1);
    m_connRows.remove(index, count);
    invalidateRowCache();
    endRemoveRows();
}

void ConnSearchModel::appendConnRows(qint64 connIdFrom)
{
    QVector<ConnRow> connRows;
    loadConnRows(connIdFrom, connRows);

    appendMatchedConnRows(connRows);
}

void ConnSearchModel::appendMatchedConnRows(const QVector<ConnRow> &connRows)
{
    const QVector<ConnRow> matchedRows = matchedConnRows(connRows);

    if (matchedRows.isEmpty())
        return;

    if (isSorting()) {
        appendConnRowsSorted(matchedRows);
    } else {
        insertConnRowsByTime(m_connRows.size(), matchedRows);
    }

    removeConnRowsOverLimit();
}

void ConnSearchModel::removeConnRowsOverLimit()
{
    removeConnRowsAt(0, m_connRows.size() - foundConnsLimit());
}

void ConnSearchModel::loadConnHosts(QVector<ConnRow> &connRows, qint64 connIdMin) const
{
    // The rows are ascending by conn_id
    auto rowIt = std::upper_bound(connRows.begin(), connRows.end(), connIdMin,
            [](qint64 id, const ConnRow &connRow) { return id < connRow.connId; });
    if (rowIt == connRows.end())
        return;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(StatSql::sqlSelectConnHosts).vars({ rowIt->connId }).prepare(stmt))
        return;

    while (stmt.step() == SqliteStmt::StepRow) {
        const qint64 connId = stmt.columnInt64(0);

        rowIt = std::lower_bound(rowIt, connRows.end(), connId,
                [](const ConnRow &connRow, qint64 id) { return connRow.connId < id; });
        if (rowIt == connRows.end())
            break;

        if (rowIt->connId == connId) {
            rowIt->remoteHost = stmt.columnText(1);
        }
    }
}

void ConnSearchModel::loadConnRows(qint64 connIdFrom, QVector<ConnRow> &connRows, int count)
{
    const int oldCount = connRows.size();

    loadConnRowsBySql(sqlSearch(/*isBefore=*/false), connIdFrom, count, connRows);

    if (connRows.size() > oldCount) {
        m_lastConnId = connRows.constLast().connId;
    }
}

void ConnSearchModel::loadConnRowsBefore(
        qint64 connIdTo, QVector<ConnRow> &connRows, int count)
{
    const int oldCount = connRows.size();

    loadConnRowsBySql(sqlSearch(/*isBefore=*/true), connIdTo, count, connRows);

    // The rows are loaded descending by conn_id
    std::reverse(connRows.begin() + oldCount, connRows.end());
}

QString ConnSearchModel::sqlSearch(bool isBefore) const
{
    return sqlBase() + (isBefore ? " WHERE t.conn_id < ?1" : " WHERE t.conn_id > ?1")
            + sqlSearchConds()
            + (isBefore ? " ORDER BY t.conn_id DESC LIMIT ?2;" : " ORDER BY t.conn_id LIMIT ?2;");
}

void ConnSearchModel::loadConnRowsBySql(
        const QString &sql, qint64 connId, int count, QVector<ConnRow> &connRows)
{
    QVariantList vars = { connId, count };
    fillSearchVars(vars);

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepare(stmt))
        return;

    ConnRow connRow;

    while (stmt.step() == SqliteStmt::StepRow) {
        loadConnRow(connRow, stmt);
        shareAppPath(connRow);

        connRows.append(connRow);
    }
}

void ConnSearchModel::shareAppPath(ConnRow &connRow)
{
    const auto it = m_appPaths.constFind(connRow.appId);

    if (it != m_appPaths.constEnd()) {
        connRow.appPath = it.value();
    } else {
        m_appPaths.insert(connRow.appId, connRow.appPath);
    }
}

void ConnSearchModel::prependMatchedConnRows(const QVector<ConnRow> &connRows)
{
    QVector<ConnRow> matchedRows = matchedConnRows(connRows);

    // The newest ones up to the limit
    const int excessCount = m_connRows.size() + matchedRows.size() - foundConnsLimit();
    if (excessCount > 0) {
        matchedRows.remove(0, qMin(excessCount, matchedRows.size()));
    }

    if (matchedRows.isEmpty())
        return;

    if (isSorting()) {
        prependConnRowsSorted(matchedRows);
    } else {
        insertConnRowsByTime(0, matchedRows);
    }
}

void ConnSearchModel::insertConnRows(int index, const QVector<ConnRow> &connRows)
{
    if (index == m_connRows.size()) {
        m_connRows.append(connRows);
        return;
    }

    m_connRows = m_connRows.mid(0, index) + connRows + m_connRows.mid(index);
}

void ConnSearchModel::insertConnRowsByTime(int index, const QVector<ConnRow> &connRows)
{
    const int count = connRows.size();
    const int first = isAscendingOrder() ? index : (m_connRows.size() - index);

    beginInsertRows({}, first, first + count - 1);
    insertConnRows(index, connRows);
    invalidateRowCache();
    endInsertRows();
}

void ConnSearchModel::insertFirstConnRowsSorted(const QVector<ConnRow> &connRows)
{
    // The loaded rows are sorted at once
    beginInsertRows({}, 0, connRows.size() - 1);
    m_connRows = connRows;
    sortConnRows();
    invalidateRowCache();
    endInsertRows();
}

void ConnSearchModel::appendConnRowsSorted(const QVector<ConnRow> &connRows)
{
    if (m_connRows.isEmpty()) {
        insertFirstConnRowsSorted(connRows);
        return;
    }

    for (const auto &connRow : connRows) {
        m_connRows.append(connRow);
        insertConnRowSorted(m_connRows.size() - 1);
    }
}

void ConnSearchModel::prependConnRowsSorted(const QVector<ConnRow> &connRows)
{
    if (m_connRows.isEmpty()) {
        insertFirstConnRowsSorted(connRows);
        return;
    }

    const int oldCount = m_connRows.size();
    const int count = connRows.size();

    // The rows are inserted at the end, then sorted at once
    beginInsertRows({}, oldCount, oldCount + count - 1);
    insertConnRows(0, connRows);
    m_sortedIndexes.shiftInserted(0, count);
    for (int index = 0; index < count; ++index) {
        m_sortedIndexes.insert(oldCount + index, index);
    }
    invalidateRowCache();
    endInsertRows();

    resortConnRows();
}

void ConnSearchModel::insertConnRowSorted(int index)
{
    const int row =
            m_sortedIndexes.insertRow(index, [&](int i, int j) { return isConnRowLess(i, j); });

    beginInsertRows({}, row, row);
    m_sortedIndexes.insert(row, index);
    invalidateRowCache();
    endInsertRows();
}

void ConnSearchModel::removeConnRowsSorted(int index, int count)
{
    // The removed rows are scattered: remove them by the runs of adjacent ones
    for (int row = m_sortedIndexes.size() - 1; row >= 0; --row) {
        if (m_sortedIndexes.isRowIn(row, index, count)) {
            row = removeSortedRowsRun(row, index, count);
        }
    }

    m_connRows.remove(index, count);
    m_sortedIndexes.shiftRemoved(index, count);
    m_rowComparator.trimHostNames(m_connRows);

    invalidateRowCache();
}

int ConnSearchModel::removeSortedRowsRun(int lastRow, int index, int count)
{
    const int firstRow = m_sortedIndexes.runFirstRow(lastRow, index, count);

    beginRemoveRows({}, firstRow, lastRow);
    m_sortedIndexes.removeRows(firstRow, lastRow);
    invalidateRowCache();
    endRemoveRows();

    return firstRow;
}

int ConnSearchModel::shownConnRowsCount() const
{
    return isSorting() ? m_sortedIndexes.size() : m_connRows.size();
}

int ConnSearchModel::connRowIndex(int row) const
{
    if (isSorting()) {
        return m_sortedIndexes.at(row);
    }

    return isAscendingOrder() ? row : (m_connRows.size() - row - 1);
}

QVector<int> ConnSearchModel::connRowIndexes() const
{
    const int count = shownConnRowsCount();

    QVector<int> indexes(count);
    for (int row = 0; row < count; ++row) {
        indexes[row] = connRowIndex(row);
    }

    return indexes;
}

bool ConnSearchModel::isConnRowLess(int index, int otherIndex)
{
    const int cmp = m_rowComparator.compare(
            m_connRows[index], m_connRows[otherIndex], ConnListColumn(sortColumn()));

    // The equal ones by the time
    const int order = (cmp != 0) ? cmp : (index - otherIndex);

    return isAscendingOrder() ? (order < 0) : (order > 0);
}

void ConnSearchModel::sortConnRows()
{
    m_sortedIndexes.clear();

    if (!isSorting())
        return;

    m_sortedIndexes.sort(m_connRows.size(), [&](int i, int j) { return isConnRowLess(i, j); });
}

void ConnSearchModel::resortConnRows()
{
    const QVector<int> oldIndexes = m_sortedIndexes.indexes();

    resortConnRows(oldIndexes);
}

void ConnSearchModel::resortConnRows(const QVector<int> &oldIndexes)
{
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);

    sortConnRows();
    changePersistentRows(oldIndexes);
    invalidateRowCache();

    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}

void ConnSearchModel::changePersistentRows(const QVector<int> &oldIndexes)
{
    const QModelIndexList oldList = persistentIndexList();
    if (oldList.isEmpty())
        return;

    QVector<int> rows(m_connRows.size());
    for (int row = 0; row < rows.size(); ++row) {
        rows[connRowIndex(row)] = row;
    }

    QModelIndexList newList;
    newList.reserve(oldList.size());

    for (const auto &oldIndex : oldList) {
        const int row = rows[oldIndexes[oldIndex.row()]];
        newList.append(index(row, oldIndex.column()));
    }

    changePersistentIndexList(oldList, newList);
}

QVector<qint64> ConnSearchModel::connIds() const
{
    QVector<qint64> connIds;
    connIds.reserve(m_connRows.size());

    for (const auto &connRow : m_connRows) {
        connIds.append(connRow.connId);
    }

    return connIds;
}
