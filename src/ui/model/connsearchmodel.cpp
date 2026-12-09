#include "connsearchmodel.h"

#include <QHash>

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <fortglobal.h>
#include <stat/statsql.h>
#include <util/fileutil.h>
#include <util/net/countryrange.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

using namespace Fort;

namespace {

using AppTextHash = ConnSearchModel::AppTextHash;

const QString &appSearchText(AppTextHash &appTexts, const QString &appPath)
{
    QString &text = appTexts[appPath];

    if (text.isEmpty()) {
        text = FileUtil::fileName(appPath) + '\n' + appInfoCache()->appName(appPath);
    }

    return text;
}

QString connSearchText(const Conn &conn, const QString &appText)
{
    const bool isIPv6 = conn.isIPv6;

    const QStringList list = {
        appText,
        QString::number(conn.pid),
        NetUtil::protocolName(conn.ipProto),
        NetFormatUtil::ipToText(conn.localIp, isIPv6),
        NetUtil::serviceName(conn.localPort),
        QString::number(conn.localPort),
        NetFormatUtil::ipToText(conn.remoteIp, isIPv6),
        conn.remoteHost,
        NetUtil::serviceName(conn.remotePort),
        QString::number(conn.remotePort),
        CountryRange::codeText(conn.country),
        ConnListModel::directionText(conn.inbound),
        ConnListModel::actionText(conn.blocked),
        ConnListModel::reasonDetailsText(conn),
    };

    return list.join('\n');
}

bool isCachedTextColumn(ConnListColumn column)
{
    switch (column) {
    case ConnListColumn::Program:
    case ConnListColumn::LocalHostName:
    case ConnListColumn::RemoteHostName:
        return true;
    default:
        return false;
    }
}

}

ConnSearchModel::ConnSearchModel(QObject *parent) :
    ConnListModel(parent), m_searchTimer(TriggerTimer::SearchInterval)
{
    connect(&m_searchTimer, &QTimer::timeout, this, &ConnSearchModel::updateSearch);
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

void ConnSearchModel::sort(int column, Qt::SortOrder order)
{
    if (column == sortColumn() && order == sortOrder())
        return;

    const bool wasSearching = isSearching();
    const QVector<int> oldIndexes = wasSearching ? connRowIndexes() : QVector<int>();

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

void ConnSearchModel::updateConnIdRange()
{
    if (!isSearching()) {
        ConnListModel::updateConnIdRange();
        return;
    }

    const qint64 searchIdMin = searchConnIdMin();

    removeConnRowsBefore(searchIdMin);

    appendConnRows(qMax(m_lastConnId, searchIdMin - 1));
}

void ConnSearchModel::clearConnRows()
{
    if (!isSearching()) {
        ConnListModel::clearConnRows();
        return;
    }

    /* The conn_id-s are reused after the table's clearing */
    removeConnRowsAt(0, m_connRows.size());
    m_lastConnId = 0;
}

void ConnSearchModel::reloadConnRows()
{
    m_connRows.clear();
    m_sortedIndexes.clear();
    m_lastConnId = 0;

    if (!isSearching()) {
        ConnListModel::reloadConnRows();
        return;
    }

    reset();
    updateConnIdRange();
}

void ConnSearchModel::updateConnHosts(qint64 connIdMin)
{
    if (isSearching()) {
        loadConnHosts(m_connRows, connIdMin);
    }

    ConnListModel::updateConnHosts(connIdMin);
}

void ConnSearchModel::refreshCachedTexts()
{
    // The rows' order by the names may change
    if (isSorting() && isCachedTextColumn(ConnListColumn(sortColumn()))) {
        const QVector<int> oldIndexes = m_sortedIndexes.indexes();
        resortConnRows(oldIndexes);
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

const ConnApp *ConnSearchModel::searchApp() const
{
    const ConnApp &app = m_appliedConnFilter.app();

    return app.isNull() ? nullptr : &app;
}

QString ConnSearchModel::sqlSearchWhere() const
{
    QString sql = " WHERE t.conn_id > ?1";

    if (searchApp()) {
        sql += " AND (a.conf_app_id = ?3 OR a.path = ?4"
               "   OR ia.conf_app_id = ?3 OR ia.path = ?4)";
    }

    return sql;
}

void ConnSearchModel::fillSearchVars(QVariantList &vars) const
{
    const ConnApp *app = searchApp();
    if (!app)
        return;

    vars << DbVar::nullable(app->confAppId) << DbVar::nullable(app->appPath);
}

qint64 ConnSearchModel::searchConnIdMin(int count)
{
    qint64 idMin = 0, idMax = 0;
    fillConnIdRange(idMin, idMax);

    /* Search in the last connections only */
    return qMax(idMin, lastConnsIdMin(idMax, count));
}

qint64 ConnSearchModel::lastConnsIdMin(qint64 idMax, int count) const
{
    const ConnApp *app = searchApp();
    if (!app) {
        return idMax - count + 1;
    }

    /* The program's last connections */
    return DbQuery(sqliteDb())
            .sql(StatSql::sqlSelectAppConnIds)
            .vars({
                    DbVar::nullable(app->confAppId),
                    DbVar::nullable(app->appPath),
                    1,
                    count - 1,
            })
            .execute()
            .toLongLong();
}

bool ConnSearchModel::isConnMatched(
        const TextMatcher &textMatcher, const Conn &conn, AppTextHash &appTexts)
{
    if (textMatcher.isEmpty())
        return true;

    const QString &appText = appSearchText(appTexts, conn.appPath);

    return textMatcher.isMatched(connSearchText(conn, appText));
}

bool ConnSearchModel::isProcMatched(
        const TextMatcher &textMatcher, const QString &appPath, quint32 pid, AppTextHash &appTexts)
{
    if (textMatcher.isEmpty())
        return true;

    const QString &appText = appSearchText(appTexts, appPath);

    return textMatcher.isMatched(appText + '\n' + QString::number(pid));
}

void ConnSearchModel::applyFilters()
{
    m_textMatcher.setFilter(m_textFilter);
    m_appliedConnFilter = m_connFilter;
    m_appliedConnsLimit = m_connsLimit;
}

QVector<ConnRow> ConnSearchModel::matchedConnRows(const QVector<ConnRow> &connRows) const
{
    if (!isFiltering())
        return connRows;

    QVector<ConnRow> matchedRows;
    AppTextHash appTexts;

    for (const auto &connRow : connRows) {
        if (m_appliedConnFilter.isMatched(connRow)
                && isConnMatched(m_textMatcher, connRow, appTexts)) {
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
        insertConnRowsSorted(matchedRows);
    } else {
        insertConnRowsByTime(matchedRows);
    }

    removeConnRowsOverLimit();
}

void ConnSearchModel::removeConnRowsOverLimit()
{
    if (m_appliedConnsLimit <= 0)
        return;

    removeConnRowsAt(0, m_connRows.size() - m_appliedConnsLimit);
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
    const QString sql = sqlBase() + sqlSearchWhere() + " ORDER BY t.conn_id LIMIT ?2;";

    QVariantList vars = { connIdFrom, count };
    fillSearchVars(vars);

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepare(stmt))
        return;

    ConnRow connRow;

    while (stmt.step() == SqliteStmt::StepRow) {
        fillConnRow(connRow, stmt);

        m_lastConnId = connRow.connId;

        connRows.append(connRow);
    }
}

void ConnSearchModel::insertConnRowsByTime(const QVector<ConnRow> &connRows)
{
    const int count = connRows.size();
    const int first = isAscendingOrder() ? m_connRows.size() : 0;

    beginInsertRows({}, first, first + count - 1);
    m_connRows.append(connRows);
    invalidateRowCache();
    endInsertRows();
}

void ConnSearchModel::insertConnRowsSorted(const QVector<ConnRow> &connRows)
{
    if (!m_connRows.isEmpty()) {
        for (const auto &connRow : connRows) {
            insertConnRowSorted(connRow);
        }
        return;
    }

    // The loaded rows are sorted at once
    beginInsertRows({}, 0, connRows.size() - 1);
    m_connRows = connRows;
    sortConnRows();
    invalidateRowCache();
    endInsertRows();
}

void ConnSearchModel::insertConnRowSorted(const ConnRow &connRow)
{
    const int index = m_connRows.size();
    m_connRows.append(connRow);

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

bool ConnSearchModel::isConnRowLess(int index, int otherIndex) const
{
    const int cmp = compareConnRows(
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
