#ifndef TABLEVIEW_H
#define TABLEVIEW_H

#include <QTableView>

#include <util/model/tablesqlmodel.h>

class TableView : public QTableView
{
    Q_OBJECT

public:
    explicit TableView(QWidget *parent = nullptr);

    QMenu *menu() const { return m_menu; }
    void setMenu(QMenu *menu) { m_menu = menu; }

    void setModel(QAbstractItemModel *model) override;

    int currentRow() const;
    QVector<int> selectedRows() const;
    QModelIndexList sortedSelectedIndexes() const;

    QString selectedText() const;
    QString cellText(const QModelIndex &index) const;

    /* The vertical scroll position relative to the row */
    int scrollOffset(int row) const;
    void setScrollOffset(int row, int offset);

    /* The rows' fixed height, 0 - by the font, icon size and style */
    void setRowsHeight(int v);

    /* Select the row (or the last one) after the model's next reset */
    void selectRowOnReset(int row) { m_resetRow = row; }

    /* Select the row by its id (the first column of the model's SELECT); false - no such row */
    bool selectId(qint64 id);

    /* Keep the selected rows by their ids (the first column of the model's SELECT):
     * restore them after the model's reset (when all its rows are loaded) or refresh;
     * the model must be set already */
    void keepSelectionByIds();

    /* The kept current row's id */
    qint64 keptCurrentId() const { return m_keptCurrentId; }

    /* Select the row by its id after the model's next reset, instead of the kept rows */
    void selectIdOnReset(qint64 id);

    /* False - don't scroll to the restored current row, but keep the visible one in place
     * after a sort; the selection must be kept already */
    void setScrollToRestoredRow(bool v);

    /* Keep the top visible row in place over the model's reload, by its id. The list scrolled
     * to its top stays there, showing the new rows; the selection must be kept already */
    void saveTopRow();
    void restoreTopRow();

signals:
    void currentIndexChanged(const QModelIndex &index);

public slots:
    void selectCell(int row, int column = 0);

    void copySelectedText();

protected:
    void changeEvent(QEvent *event) override;

    void selectionChanged(
            const QItemSelection &selected, const QItemSelection &deselected) override;
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;

    void focusInEvent(QFocusEvent *event) override;

    void contextMenuEvent(QContextMenuEvent *event) override;

    void keyPressEvent(QKeyEvent *event) override;

private:
    void onModelReset();

    void selectResetRow();

    void rememberSelection();
    void forgetSelection();
    void restoreSelection();
    void selectRowsByIds(const QVector<TableSqlModel::IdRow> &idRows, qint64 currentId);

    void saveSortOffset();
    void restoreSortOffset();

    bool isRowVisible(int row) const;
    int rowScrollPos(int row) const;

    void updateRowsHeight();
    int defaultRowsHeight() const;

private:
    bool m_scrollToRestoredRow = true;

    int m_resetRow = -1;
    int m_rowsHeight = 0;
    int m_sortOffset = 0;
    int m_topRowOffset = 0;
    int m_keptCurrentColumn = 0;

    qint64 m_keptCurrentId = 0;
    qint64 m_sortCurrentId = 0; // the current row to keep in place, 0 - none
    qint64 m_topRowId = 0; // the top row to keep in place, 0 - none

    QMenu *m_menu = nullptr;
    TableSqlModel *m_keptModel = nullptr;

    QVector<qint64> m_keptIds;
};

#endif // TABLEVIEW_H
