#ifndef CONNHISTORYMODEL_H
#define CONNHISTORYMODEL_H

#include "connhistorycolumn.h"
#include "connlistmodel.h"
#include "historymodel.h"

struct ConnHistoryRow : ConnRow
{
    qint64 duration() const { return endTime - connTime.toSecsSinceEpoch(); }

    bool opened = false;

    qint64 endTime = 0; // of the last traffic, while opened

    TrafBytes bytes; // of the whole connection
};

// The connections' history: the allowed connections with their traffic, which overlap the period
class ConnHistoryModel : public HistoryModel
{
    Q_OBJECT

public:
    explicit ConnHistoryModel(QObject *parent = nullptr);

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const ConnHistoryRow &connRowAt(int row) const;

    QString rowsAsFilter(const QVector<int> &rows) const;

    static QString columnName(ConnHistoryColumn column);

protected:
    int loadedRowCount() const override { return m_connRows.size(); }
    const TrafBytes &loadedRowBytes(int row) const override { return m_connRows[row].bytes; }
    void clearRows() override { m_connRows.clear(); }
    void appendRow(const SqliteStmt &stmt) override;

    qint64 rowIdAt(int row) const override;

    void fillConds(SqlConds &sqlConds) const override;
    void fillHostCond(SqlConds &sqlConds) const override;
    QString sqlTermHostCond(const SearchTerm &term, SqlConds &sqlConds) const override;

    QString sqlTotals() const override;

    AppText sortAppText() const override;

    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_connRow; }

    QString sqlBase() const override;
    QString sqlWhere() const override;
    QString sqlOrderColumn() const override;

private:
    QVariant headerDataDisplay(ConnHistoryColumn column, int role) const;

    QVariant dataDisplay(const ConnHistoryRow &connRow, ConnHistoryColumn column, int role) const;

    static QString durationText(const ConnHistoryRow &connRow, int role);

private:
    QVector<ConnHistoryRow> m_connRows;

    mutable ConnHistoryRow m_connRow;
};

#endif // CONNHISTORYMODEL_H
