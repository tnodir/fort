#ifndef TABLESQLMODEL_H
#define TABLESQLMODEL_H

#include <QVector>

#include <functional>

#include <sqlite/sqlite_types.h>

#include "tableitemmodel.h"

class TableSqlModel : public TableItemModel
{
    Q_OBJECT

public:
    struct IdRow
    {
        qint64 id;
        int row;
    };

    explicit TableSqlModel(QObject *parent = nullptr);

    virtual SqliteDb *sqliteDb() const = 0;

    Qt::SortOrder sortOrder() const { return m_sortOrder; }
    void setSortOrder(Qt::SortOrder v) { m_sortOrder = v; }

    bool isAscendingOrder() const { return sortOrder() == Qt::AscendingOrder; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    /* The ids (the first column of the SELECT) of the (ascending) rows, read by one pass */
    QVector<qint64> idsByRows(const QVector<int> &rows) const;
    /* The ids of the list present now, with their rows (ascending) */
    QVector<IdRow> rowsByIds(const QVector<qint64> &idList) const;

    /* The rows are inserted by parts after the reset */
    virtual bool isLoadingRows() const { return false; }

signals:
    void sortAboutToBeChanged();
    /* The rows may be loading yet */
    void sortChanged();

    /* The last part of the rows is inserted */
    void rowsLoaded();

    /* The ids got before are of other rows now, or will be reused */
    void idsChanged();

protected:
    virtual void changeSort(int column, Qt::SortOrder order);

    void invalidateRowCache() const override;

    void fillQueryVarsForRow(QVariantHash &vars, int row) const override;

    virtual int doSqlCount() const;
    virtual QString sqlCount() const;

    virtual QString sql() const;
    QString sqlRows() const;
    virtual QString sqlBase() const = 0;
    virtual QString sqlEnd() const { return QString(); }
    virtual QString sqlWhere() const { return QString(); }
    virtual QString sqlOrder() const;
    virtual QString sqlOrderAsc() const;
    virtual QString sqlOrderColumn() const;
    virtual QString sqlLimitOffset() const;

    int sortColumn() const { return m_sortColumn; }
    void setSortColumn(int v) { m_sortColumn = v; }

    int sqlRowCount() const { return m_sqlRowCount; }
    void setSqlRowCount(int v) const { m_sqlRowCount = v; }

    /* Visit the rows' ids in the rows' order, while visit() returns true */
    virtual void walkIds(const std::function<bool(int row, qint64 id)> &visit) const;

private:
    int m_sortColumn = -1;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    mutable int m_sqlRowCount = -1;
};

#endif // TABLESQLMODEL_H
