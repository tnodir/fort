#include "historymodel.h"

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitedbext.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfocache.h>
#include <fortglobal.h>
#include <stat/conntrafmanager.h>
#include <util/fileutil.h>
#include <util/net/netformatutil.h>
#include <util/textmatcher.h>

using namespace Fort;

namespace {

QString likePattern(const QString &word)
{
    QString pattern = word;
    for (const char c : { '\\', '%', '_' }) {
        pattern.replace(QLatin1Char(c), QString('\\') + QLatin1Char(c));
    }

    return '%' + pattern + '%';
}

}

void HistoryModel::SqlConds::add(const QString &cond, const QString &varName, const QVariant &var)
{
    conds << cond;
    vars.insert(varName, var);
}

QString HistoryModel::SqlConds::sqlWhere() const
{
    return conds.isEmpty() ? QString() : (" WHERE " + conds.join(" AND "));
}

HistoryModel::HistoryModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *HistoryModel::sqliteDb() const
{
    return connTrafManager()->sqliteDb();
}

void HistoryModel::initialize()
{
    connect(connTrafManager(), &ConnTrafManager::historyChanged, this,
            &HistoryModel::onHistoryChanged);
    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &HistoryModel::onAppInfosChanged);
}

bool HistoryModel::isDbOpened() const
{
    return sqliteDb()->isOpened();
}

void HistoryModel::setActive(bool v)
{
    m_isActive = v;

    if (isActive() && !m_isLoaded) {
        reset();
    }
}

void HistoryModel::setFilter(const ConnHistoryFilter &filter)
{
    if (m_filter == filter)
        return;

    m_filter = filter;

    // By the activation, else by the timer
    m_isLoaded = false;

    resetLater();
}

void HistoryModel::setUnit(TrafUnitType::TrafUnit v)
{
    if (unit() == v)
        return;

    m_unitType.setUnit(v);

    refresh();
}

void HistoryModel::reset()
{
    cancelResetLater();

    if (!isActive()) {
        m_isLoaded = false;
        return;
    }

    beginResetModel();
    loadRows();
    invalidateRowCache();
    endResetModel();
}

void HistoryModel::reload()
{
    emit rowsAboutToBeReloaded();

    reset();

    emit rowsReloaded();
}

void HistoryModel::onHistoryChanged()
{
    if (isAutoReloaded() || !m_isLoaded) {
        reload();
    }
}

void HistoryModel::onAppInfosChanged()
{
    // The file names and paths don't change
    const bool isAppsOrderChanged = isActive() && isDbOpened() && sortAppText() == AppTextName
            && sortedAppIds() != m_sortedAppIds;

    if (isAppsOrderChanged) {
        reset();
    } else {
        refresh();
    }
}

void HistoryModel::loadRows()
{
    clearRows();
    setTotals(0, {});

    m_isLoaded = isDbOpened();
    if (!m_isLoaded)
        return;

    m_sqlConds = {};
    fillConds(m_sqlConds);

    updateAppOrder();

    DbQuery(sqliteDb())
            .sql(sqlRows() + ';')
            .vars(sqlConds().vars)
            .walkRows([&](const SqliteStmt &stmt) {
                appendRow(stmt);
                return true;
            });

    loadTotals();
}

void HistoryModel::loadTotals()
{
    const int rowCount = loadedRowCount();

    // All the found rows are loaded
    if (rowCount < maxRowCount) {
        TrafBytes bytes;
        for (int row = 0; row < rowCount; ++row) {
            bytes += loadedRowBytes(row);
        }

        setTotals(rowCount, bytes);
        return;
    }

    const QString sql = sqlTotals() + sqlConds().sqlWhere() + ';';

    SqliteStmt stmt;
    if (DbQuery(sqliteDb()).sql(sql).vars(sqlConds().vars).prepareRow(stmt)) {
        setTotals(stmt.columnInt(0), { stmt.columnInt64(1), stmt.columnInt64(2) });
    }
}

void HistoryModel::setTotals(int count, const TrafBytes &bytes)
{
    m_totalCount = count;
    m_totalBytes = bytes;
}

void HistoryModel::fillConds(SqlConds &sqlConds) const
{
    if (filter().inboundState != Qt::PartiallyChecked) {
        sqlConds.add("t.inbound = :inbound", ":inbound", filter().inboundState == Qt::Checked);
    }

    if (!filter().app.isNull()) {
        fillAppCond(sqlConds);
    }

    if (!filter().hostName.isEmpty()) {
        fillHostCond(sqlConds);
    }

    fillTextConds(sqlConds);
}

void HistoryModel::fillAppCond(SqlConds &sqlConds) const
{
    const ConnApp &app = filter().app;

    sqlConds.add("t.app_id IN (SELECT app_id FROM app"
                 "  WHERE conf_app_id = :conf_app_id OR path = :app_path)",
            ":conf_app_id", DbVar::nullable(app.confAppId));
    sqlConds.vars.insert(":app_path", DbVar::nullable(app.appPath));
}

void HistoryModel::fillTextConds(SqlConds &sqlConds) const
{
    const QString &text = filter().text;

    if (text.startsWith('/')) {
        const QString pattern = text.mid(1);
        if (!pattern.isEmpty()) {
            addTermCond(pattern, /*isRegexp=*/true, sqlConds);
        }
        return;
    }

    const QStringList words = text.split(' ', Qt::SkipEmptyParts);
    for (const QString &word : words) {
        addTermCond(word, /*isRegexp=*/false, sqlConds);
    }
}

void HistoryModel::addTermCond(const QString &word, bool isRegexp, SqlConds &sqlConds) const
{
    SearchTerm term;
    term.isRegexp = isRegexp;
    term.isIp = !isRegexp && NetFormatUtil::textToIp(word, term.ip, term.isIPv6);
    term.varName = ":term" + QString::number(sqlConds.vars.size());

    // The address as it's written for the host without a name
    const QString hostWord = term.isIp ? NetFormatUtil::ipToText(term.ip, term.isIPv6) : word;

    sqlConds.vars.insert(term.varName, isRegexp ? hostWord : likePattern(hostWord));

    const QString hostCond = sqlTermHostCond(term, sqlConds);

    sqlConds.add('(' + hostCond + " OR t.app_id IN (" + sqlTermAppIds(word, isRegexp) + "))");
}

QString HistoryModel::sqlTermNameCond(const QString &column, const SearchTerm &term)
{
    return column
            + (term.isRegexp ? (" REGEXP " + term.varName)
                             : (" LIKE " + term.varName + " ESCAPE '\\'"));
}

// By the programs' names too, which aren't in the DB
QString HistoryModel::sqlTermAppIds(const QString &word, bool isRegexp) const
{
    TextMatcher matcher;
    matcher.setFilter(isRegexp ? ('/' + word) : word);

    QStringList appIds;

    walkApps([&](qint64 appId, const QString &appPath) {
        const QString text = FileUtil::fileName(appPath) + '\n' + appPath + '\n'
                + appInfoCache()->appName(appPath);

        if (matcher.isMatched(text)) {
            appIds << QString::number(appId);
        }
    });

    return appIds.join(',');
}

void HistoryModel::walkApps(
        const std::function<void(qint64 appId, const QString &appPath)> &visit) const
{
    DbQuery(sqliteDb()).sql("SELECT app_id, path FROM app;").walkRows([&](const SqliteStmt &stmt) {
        visit(stmt.columnInt64(0), stmt.columnText(1));
        return true;
    });
}

QString HistoryModel::sqlAppOrder()
{
    return "HISTORY_APP_ORDER(t.app_id)";
}

QString HistoryModel::appText(const QString &appPath) const
{
    switch (sortAppText()) {
    case AppTextName:
        return appInfoCache()->appName(appPath);
    case AppTextFileName:
        return FileUtil::fileName(appPath);
    default:
        return appPath;
    }
}

QVector<qint64> HistoryModel::sortedAppIds() const
{
    struct SortedApp
    {
        qint64 appId;
        QString text;
        QString path;
    };

    QVector<SortedApp> apps;

    walkApps([&](qint64 appId, const QString &appPath) {
        apps.append({ appId, appText(appPath), appPath });
    });

    std::sort(apps.begin(), apps.end(), [](const SortedApp &a, const SortedApp &b) {
        const int cmp = QString::compare(a.text, b.text, Qt::CaseInsensitive);

        return (cmp != 0) ? (cmp < 0) : (a.path < b.path);
    });

    QVector<qint64> appIds;
    for (const auto &app : std::as_const(apps)) {
        appIds.append(app.appId);
    }

    return appIds;
}

void HistoryModel::updateAppOrder()
{
    m_sortedAppIds.clear();

    if (sortAppText() == AppTextNone)
        return;

    m_sortedAppIds = sortedAppIds();

    SqliteDbExt::setIdOrderFunction(sqliteDb(), "HISTORY_APP_ORDER", m_sortedAppIds);
}

void HistoryModel::walkIds(const std::function<bool(int row, qint64 id)> &visit) const
{
    const int count = loadedRowCount();

    for (int row = 0; row < count; ++row) {
        if (!visit(row, rowIdAt(row)))
            break;
    }
}
