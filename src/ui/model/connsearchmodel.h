#ifndef CONNSEARCHMODEL_H
#define CONNSEARCHMODEL_H

#include <QHash>
#include <QTimer>
#include <QVector>

#include <util/conf/connlistfilter.h>
#include <util/model/sortedindexes.h>
#include <util/textmatcher.h>
#include <util/triggertimer.h>

#include "connlistmodel.h"
#include "connrowcomparator.h"

class ConnTextMatcher;

// The Programs' Groups, without the Programs without Groups
struct ConnAppGroups
{
    bool operator==(const ConnAppGroups &o) const = default;

    QHash<qint64, quint32> byId; // by conf_app_id
    QHash<QString, quint32> byPath; // of the not wildcard Programs
};

class ConnSearchModel : public ConnListModel
{
    Q_OBJECT

public:
    /* The found connections to keep in memory */
    static constexpr int foundConnsMax = 100000;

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

    /* The older connections are being searched */
    bool isScanning() const { return m_scanTimer.isActive(); }

    bool isLoadingRows() const override { return isScanning(); }

    /* Without the limit, the found connections reached their maximum */
    bool isFoundConnsMax() const;

    /* The not matched rows too */
    void loadConnRows(qint64 connIdFrom, QVector<ConnRow> &connRows, int count = connsBatchCount);

    /* The last ones before the id, ascending by conn_id; the not matched rows too */
    void loadConnRowsBefore(
            qint64 connIdTo, QVector<ConnRow> &connRows, int count = connsBatchCount);

    /* The matched rows' ids */
    QVector<qint64> connIds() const;

signals:
    void scanningChanged();

public slots:
    void updateSearchLater();
    void refreshAppGroups();

protected slots:
    void updateConnIdRange() override;
    void clearConnRows() override;
    void reloadConnRows() override;
    void updateConnHosts(qint64 connIdMin) override;
    void refreshCachedTexts() override;

    virtual void updateSearch();

protected:
    void changeSort(int column, Qt::SortOrder order) override;

    /* Reset the model and load the matched rows */
    virtual void startSearch();

    /* The connections loaded at once */
    static constexpr int connsBatchCount = 5000;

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

    /* The conditions after the conn_id's one */
    virtual QString sqlSearchConds() const;
    virtual void fillSearchVars(QVariantList &vars) const;

    void applyFilters();

    /* The rows matched by the text filter and the filter */
    QVector<ConnRow> matchedConnRows(const QVector<ConnRow> &connRows) const;

    void setConnRows(const QVector<ConnRow> &connRows);
    void removeConnRowsAt(int index, int count);
    void appendConnRows(qint64 connIdFrom);
    void appendMatchedConnRows(const QVector<ConnRow> &connRows);

    /* The oldest rows beyond the found connections' limit */
    void removeConnRowsOverLimit();

    /* The host names of the loaded rows after the id, set after their loading */
    void loadConnHosts(QVector<ConnRow> &connRows, qint64 connIdMin) const;

private:
    void setupScanTimer();

    void startScan(qint64 connIdTo);
    void stopScan();

    /* Search the batch of the older connections */
    void scanConnRows();

    /* The applied limit, else the maximum */
    int foundConnsLimit() const;

    static ConnAppGroups loadAppGroups();
    quint32 appGroups(const ConnRow &connRow) const;
    bool isConnMatched(const ConnRow &connRow, ConnTextMatcher &textMatcher) const;

    QString sqlSearch(bool isBefore) const;
    void loadConnRowsBySql(
            const QString &sql, qint64 connId, int count, QVector<ConnRow> &connRows);

    /* The program's path is shared by its rows */
    void shareAppPath(ConnRow &connRow);

    void removeConnRowsBefore(qint64 idMin);

    /* The older ones, up to the found connections' limit */
    void prependMatchedConnRows(const QVector<ConnRow> &connRows);

    void insertConnRows(int index, const QVector<ConnRow> &connRows);
    void insertConnRowsByTime(int index, const QVector<ConnRow> &connRows);
    void insertFirstConnRowsSorted(const QVector<ConnRow> &connRows);
    void appendConnRowsSorted(const QVector<ConnRow> &connRows);
    void prependConnRowsSorted(const QVector<ConnRow> &connRows);
    void insertConnRowSorted(int index);

    void removeConnRowsSorted(int index, int count);
    int removeSortedRowsRun(int lastRow, int index, int count);

    /* The shown rows' count */
    int shownConnRowsCount() const;

    /* The row's index in m_connRows */
    int connRowIndex(int row) const;
    QVector<int> connRowIndexes() const;

    bool isConnRowLess(int index, int otherIndex);

    void sortConnRows();
    void resortConnRows();
    void resortConnRows(const QVector<int> &oldIndexes);
    void changePersistentRows(const QVector<int> &oldIndexes);

private:
    ConnListFilter m_connFilter;
    ConnListFilter m_appliedConnFilter;

    int m_connsLimit = 0;
    int m_appliedConnsLimit = 0;

    qint64 m_lastConnId = 0; // the last loaded conn_id
    qint64 m_scanConnId = 0; // the oldest scanned conn_id

    QString m_textFilter;

    TextMatcher m_textMatcher;

    QHash<qint64, QString> m_appPaths; // by app_id-s of the loaded rows
    ConnAppGroups m_appGroups; // for the applied filter by Groups, else empty

    QVector<ConnRow> m_connRows; // matched, ascending by conn_id
    SortedIndexes m_sortedIndexes; // of m_connRows by the rows, when sorted by another column
    ConnRowComparator m_rowComparator;

    TriggerTimer m_searchTimer;
    QTimer m_scanTimer; // a batch per event loop's iteration
};

#endif // CONNSEARCHMODEL_H
