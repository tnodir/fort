#ifndef TRAFHISTORYMODEL_H
#define TRAFHISTORYMODEL_H

#include "connlistmodel.h"
#include "historymodel.h"
#include "trafhistorycolumn.h"

// The grouped traffic: only the group's fields are filled. The host's name (its address without
// a name) is the remoteHost, the port is the local one of the inbound connections
struct TrafHistoryRow : ConnRow
{
    qint64 hostId = 0;

    TrafBytes bytes;
};

enum class TrafHistoryGroup : qint8 {
    Programs = 0,
    Hosts,
    Details, // by the program, host, port, protocol and direction
};

// The connections' history: the programs' and hosts' traffic of the period's hours
class TrafHistoryModel : public HistoryModel
{
    Q_OBJECT

public:
    explicit TrafHistoryModel(QObject *parent = nullptr);

    TrafHistoryGroup group() const { return m_group; }
    // Sorts by the sum, when the group hasn't the sorted column
    void setGroup(TrafHistoryGroup v);

    TrafHistoryColumn sortedColumn() const { return TrafHistoryColumn(sortColumn()); }

    bool hasColumn(TrafHistoryColumn column) const;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const TrafHistoryRow &trafRowAt(int row) const;

    // The hosts over the limit of a program's ones
    bool isOtherHost(const TrafHistoryRow &trafRow) const;

    // The row's group: its fields' texts
    QString rowText(int row) const;

    // The graph's periods by the filter's one
    TrafUnitType::TrafType trafType() const;

    // The row's traffic from the latest period, of all the rows without it (-1)
    QVector<TrafTimeBytes> trafficPeriods(int row) const;

    static QString columnName(TrafHistoryColumn column);

protected:
    // The traffic of a longer period is read too long
    bool isAutoReloaded() const override { return filter().period <= HistoryPeriod::Last30Days; }

    int loadedRowCount() const override { return m_trafRows.size(); }
    const TrafBytes &loadedRowBytes(int row) const override { return m_trafRows[row].bytes; }
    void clearRows() override { m_trafRows.clear(); }
    void appendRow(const SqliteStmt &stmt) override;

    qint64 rowIdAt(int row) const override;

    void fillConds(SqlConds &sqlConds) const override;
    void fillHostCond(SqlConds &sqlConds) const override;
    QString sqlTermHostCond(const SearchTerm &term, SqlConds &sqlConds) const override;

    QString sqlTotals() const override;

    AppText sortAppText() const override;

    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_trafRow; }

    QString sqlBase() const override;
    QString sqlEnd() const override;
    QString sqlOrderColumn() const override;

private:
    QVariant headerDataDisplay(TrafHistoryColumn column, int role) const;
    QVariant headerDataDecoration(TrafHistoryColumn column) const;

    QVariant dataDisplay(const TrafHistoryRow &trafRow, TrafHistoryColumn column, int role) const;
    QString hostText(const TrafHistoryRow &trafRow, int role) const;

    void fillRowConds(const TrafHistoryRow &trafRow, SqlConds &sqlConds) const;

private:
    TrafHistoryGroup m_group = TrafHistoryGroup::Programs;

    QVector<TrafHistoryRow> m_trafRows;

    mutable TrafHistoryRow m_trafRow;
};

#endif // TRAFHISTORYMODEL_H
