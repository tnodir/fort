#include "connsearchmodel.h"

#include <QHash>

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <fortglobal.h>
#include <stat/statsql.h>
#include <util/fileutil.h>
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
        ConnListModel::directionText(conn.inbound),
        ConnListModel::actionText(conn.blocked),
        ConnListModel::reasonDetailsText(conn),
    };

    return list.join('\n');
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

bool ConnSearchModel::updateTableRow(const QVariantHash &vars, int row) const
{
    if (!isSearching())
        return ConnListModel::updateTableRow(vars, row);

    if (!isAscendingOrder()) {
        row = m_connRows.size() - row - 1;
    }

    if (row < 0 || row >= m_connRows.size())
        return false;

    connRow() = m_connRows[row];

    return true;
}

int ConnSearchModel::doSqlCount() const
{
    return isSearching() ? m_connRows.size() : ConnListModel::doSqlCount();
}

void ConnSearchModel::updateSearch()
{
    applyFilters();

    reloadConnRows();
}

qint64 ConnSearchModel::lastConnsIdMin(qint64 idMax, int count) const
{
    return idMax - count + 1;
}

QString ConnSearchModel::sqlSearchWhere() const
{
    return " WHERE t.conn_id > ?1";
}

qint64 ConnSearchModel::searchConnIdMin(int count)
{
    qint64 idMin = 0, idMax = 0;
    fillConnIdRange(idMin, idMax);

    /* Search in the last connections only */
    return qMax(idMin, lastConnsIdMin(idMax, count));
}

bool ConnSearchModel::isConnMatched(
        const TextMatcher &textMatcher, const Conn &conn, AppTextHash &appTexts)
{
    if (textMatcher.isEmpty())
        return true;

    const QString &appText = appSearchText(appTexts, conn.appPath);

    return textMatcher.isMatched(connSearchText(conn, appText));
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

    const int count = matchedRows.size();
    if (count == 0)
        return;

    const int first = isAscendingOrder() ? m_connRows.size() : 0;

    beginInsertRows({}, first, first + count - 1);
    m_connRows.append(matchedRows);
    invalidateRowCache();
    endInsertRows();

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

QVector<qint64> ConnSearchModel::connIds() const
{
    QVector<qint64> connIds;
    connIds.reserve(m_connRows.size());

    for (const auto &connRow : m_connRows) {
        connIds.append(connRow.connId);
    }

    return connIds;
}
