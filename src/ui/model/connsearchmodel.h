#ifndef CONNSEARCHMODEL_H
#define CONNSEARCHMODEL_H

#include <QHash>
#include <QVector>

#include <util/conf/connlistfilter.h>
#include <util/model/sortedindexes.h>
#include <util/textmatcher.h>
#include <util/triggertimer.h>

#include "connlistmodel.h"

class ConnSearchModel : public ConnListModel
{
    Q_OBJECT

public:
    explicit ConnSearchModel(QObject *parent = nullptr);

    const QString &textFilter() const { return m_textFilter; }
    void setTextFilter(const QString &filter);

    const ConnListFilter &connFilter() const { return m_connFilter; }
    void setConnFilter(const ConnListFilter &filter);

    /* The count of the last (matched) connections to show, 0: all */
    int connsLimit() const { return m_connsLimit; }
    void setConnsLimit(int v);

    /* The search or the filter is applied */
    bool isFiltering() const { return !m_textMatcher.isEmpty() || !m_appliedConnFilter.isEmpty(); }

    /* The rows are sorted by another column than the time */
    bool isSorting() const { return sortColumn() != int(ConnListColumn::Time); }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    /* The first of the last connections to search */
    qint64 searchConnIdMin(int count = searchConnsMax);

    /* The not matched rows too */
    void loadConnRows(qint64 connIdFrom, QVector<ConnRow> &connRows, int count = searchConnsMax);

    /* The matched rows' ids */
    QVector<qint64> connIds() const;

    using AppTextHash = QHash<QString, QString>; // by app path

    /* The programs' texts are cached in appTexts */
    static bool isConnMatched(
            const TextMatcher &textMatcher, const Conn &conn, AppTextHash &appTexts);
    static bool isProcMatched(const TextMatcher &textMatcher, const QString &appPath, quint32 pid,
            AppTextHash &appTexts);

public slots:
    void updateSearchLater();

protected slots:
    void updateConnIdRange() override;
    void clearConnRows() override;
    void reloadConnRows() override;
    void updateConnHosts(qint64 connIdMin) override;
    void refreshCachedTexts() override;

    virtual void updateSearch();

protected:
    static constexpr int searchConnsMax = 5000;

    qint64 lastConnId() const { return m_lastConnId; }

    const QVector<ConnRow> &connRows() const { return m_connRows; }

    bool updateTableRow(const QVariantHash &vars, int row) const override;

    qint64 connIdByIndex(int row) const override;

    int doSqlCount() const override;

    int shownConnsLimit() const override { return m_appliedConnsLimit; }

    /* The rows are searched or sorted, and loaded */
    virtual bool isSearching() const { return isFiltering() || isSorting(); }

    /* The program to search the connections of, nullptr: all */
    virtual const ConnApp *searchApp() const;

    virtual QString sqlSearchWhere() const;
    virtual void fillSearchVars(QVariantList &vars) const;

    void applyFilters();

    /* The rows matched by the text filter and the filter */
    QVector<ConnRow> matchedConnRows(const QVector<ConnRow> &connRows) const;

    void setConnRows(const QVector<ConnRow> &connRows);
    void removeConnRowsAt(int index, int count);
    void appendConnRows(qint64 connIdFrom);
    void appendMatchedConnRows(const QVector<ConnRow> &connRows);

    /* The oldest rows beyond the shown connections' limit */
    void removeConnRowsOverLimit();

    /* The host names of the loaded rows after the id, set after their loading */
    void loadConnHosts(QVector<ConnRow> &connRows, qint64 connIdMin) const;

private:
    /* The first of the last connections to search */
    qint64 lastConnsIdMin(qint64 idMax, int count) const;

    void removeConnRowsBefore(qint64 idMin);

    void insertConnRowsByTime(const QVector<ConnRow> &connRows);
    void insertConnRowsSorted(const QVector<ConnRow> &connRows);
    void insertConnRowSorted(const ConnRow &connRow);

    void removeConnRowsSorted(int index, int count);
    int removeSortedRowsRun(int lastRow, int index, int count);

    /* The shown rows' count */
    int shownConnRowsCount() const;

    /* The row's index in m_connRows */
    int connRowIndex(int row) const;
    QVector<int> connRowIndexes() const;

    bool isConnRowLess(int index, int otherIndex) const;

    void sortConnRows();
    void resortConnRows(const QVector<int> &oldIndexes);
    void changePersistentRows(const QVector<int> &oldIndexes);

private:
    ConnListFilter m_connFilter;
    ConnListFilter m_appliedConnFilter;

    int m_connsLimit = 0;
    int m_appliedConnsLimit = 0;

    qint64 m_lastConnId = 0; // the last loaded conn_id

    QString m_textFilter;

    TextMatcher m_textMatcher;

    QVector<ConnRow> m_connRows; // matched, ascending by conn_id
    SortedIndexes m_sortedIndexes; // of m_connRows by the rows, when sorted by another column

    TriggerTimer m_searchTimer;
};

#endif // CONNSEARCHMODEL_H
