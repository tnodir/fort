#include "tableview.h"

#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>

#include <algorithm>

#include <manager/windowmanager.h>
#include <util/guiutil.h>

namespace {

QChar cellSeparator(const QModelIndex &prevIndex, const QModelIndex &index)
{
    if (!prevIndex.isValid()) {
        return QChar();
    }

    return (prevIndex.row() != index.row()) ? '\n' : '\t';
}

}

TableView::TableView(QWidget *parent) : QTableView(parent)
{
    setWordWrap(false);
    setTextElideMode(Qt::ElideMiddle);
    setAlternatingRowColors(true);
    setTabKeyNavigation(false);
    setIconSize(WindowManager::listIconSize());

    updateRowsHeight();

    connect(this, &QAbstractItemView::iconSizeChanged, this, &TableView::updateRowsHeight);
}

void TableView::setModel(QAbstractItemModel *model)
{
    QTableView::setModel(model);

    connect(model, &QAbstractItemModel::modelReset, this, &TableView::onModelReset);
}

int TableView::currentRow() const
{
    return currentIndex().row();
}

QVector<int> TableView::selectedRows() const
{
    QSet<int> rowsSet;
    const auto indexes = selectedIndexes();
    for (const auto &index : indexes) {
        rowsSet.insert(index.row());
    }

    const int row = currentRow();
    if (row >= 0) {
        rowsSet.insert(row);
    }

    auto rows = rowsSet.values();
    std::sort(rows.begin(), rows.end());
    return rows.toVector();
}

QModelIndexList TableView::sortedSelectedIndexes() const
{
    auto indexes = selectedIndexes();
    std::sort(indexes.begin(), indexes.end());
    return indexes;
}

QString TableView::selectedText() const
{
    QString text;

    QModelIndex prevIndex;

    const auto indexes = sortedSelectedIndexes();
    for (const auto &index : indexes) {
        const QChar sep = cellSeparator(prevIndex, index);
        if (!sep.isNull()) {
            text.append(sep);
        }

        text.append(cellText(index).trimmed().replace('\n', '|'));

        prevIndex = index;
    }

    return text;
}

QString TableView::cellText(const QModelIndex &index) const
{
    const QString displayText = model()->data(index).toString();
    if (!displayText.isEmpty())
        return displayText;

    const QString tooltipText = model()->data(index, Qt::ToolTipRole).toString();
    return tooltipText;
}

int TableView::scrollOffset(int row) const
{
    return verticalScrollBar()->value() - rowScrollPos(row);
}

void TableView::setScrollOffset(int row, int offset)
{
    // Update the scroll bar's range
    doItemsLayout();

    verticalScrollBar()->setValue(rowScrollPos(row) + offset);
}

void TableView::setRowsHeight(int v)
{
    m_rowsHeight = v;

    updateRowsHeight();
}

void TableView::selectCell(int row, int column)
{
    // QTableView::selectRow() selects nothing in the right-to-left layout:
    // it looks for the column one pixel beyond the header's edge
    const auto index = model()->index(row, column);
    this->setCurrentIndex(index);
    this->scrollTo(index);
}

void TableView::keepSelectionByIds()
{
    m_keptModel = qobject_cast<TableSqlModel *>(model());
    Q_ASSERT(m_keptModel);

    connect(m_keptModel, &QAbstractItemModel::dataChanged, this, &TableView::restoreSelection);
}

void TableView::rememberSelection()
{
    if (!m_keptModel)
        return;

    const auto rows = selectedRows();
    m_keptIds = m_keptModel->idsByRows(rows);
    m_keptCurrentId = m_keptIds.value(rows.indexOf(currentRow()));
}

void TableView::restoreSelection()
{
    // Nothing was selected, or the same rows are still selected
    if (m_keptIds.isEmpty() || m_keptModel->idsByRows(selectedRows()) == m_keptIds)
        return;

    const auto rows = m_keptModel->rowsByIds(m_keptIds);

    // The rows are gone: after a refresh the selection would stay on other rows
    // (of the previous order)
    if (rows.isEmpty()) {
        clearSelection();
        m_keptIds.clear();
        return;
    }

    selectRowsByIds(rows, m_keptCurrentId);
}

void TableView::selectRowsByIds(const QVector<TableSqlModel::IdRow> &idRows, qint64 currentId)
{
    QItemSelection selection;
    int curRow = idRows.first().row; // when the current id is gone

    for (const auto &idRow : idRows) {
        const auto index = model()->index(idRow.row, 0);
        selection.select(index, index);

        if (idRow.id == currentId) {
            curRow = idRow.row;
        }
    }

    // Before the selection: else the view makes the first selected cell the current one
    selectionModel()->setCurrentIndex(model()->index(curRow, 0), QItemSelectionModel::NoUpdate);

    selectionModel()->select(
            selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);

    // The selection's signals don't come when the same rows got other ids
    rememberSelection();
}

void TableView::onModelReset()
{
    selectResetRow();

    restoreSelection();

    emit currentIndexChanged(currentIndex());
}

void TableView::selectResetRow()
{
    const int row = qMin(m_resetRow, model()->rowCount() - 1);

    m_resetRow = -1;

    if (row >= 0) {
        selectCell(row);
    }
}

void TableView::copySelectedText()
{
    GuiUtil::setClipboardData(selectedText());
}

void TableView::changeEvent(QEvent *event)
{
    QTableView::changeEvent(event);

    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
        updateRowsHeight();
        break;
    default:
        break;
    }
}

void TableView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTableView::selectionChanged(selected, deselected);

    if (selected.isEmpty()) {
        // The current cell doesn't outlive the selection (e.g. a click below the rows)
        if (selectionModel()->selection().isEmpty()) {
            selectionModel()->clearCurrentIndex();
        }
    } else if (!currentIndex().isValid()) {
        // Not by the view's setCurrentIndex(): it selects only the current row
        selectionModel()->setCurrentIndex(
                selected.first().topLeft(), QItemSelectionModel::NoUpdate);
    }

    rememberSelection();
}

void TableView::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTableView::currentChanged(current, previous);

    rememberSelection();

    emit currentIndexChanged(current);
}

void TableView::focusInEvent(QFocusEvent *event)
{
    // Without a current cell the view makes the first one current, not selecting its row,
    // unless the focus is by the mouse
    const auto reason = currentIndex().isValid() ? event->reason() : Qt::MouseFocusReason;

    QFocusEvent focusEvent(event->type(), reason);
    QTableView::focusInEvent(&focusEvent);
}

void TableView::contextMenuEvent(QContextMenuEvent *event)
{
    if (menu()) {
        menu()->popup(event->globalPos());
    }
}

void TableView::keyPressEvent(QKeyEvent *event)
{
    if (event == QKeySequence::Copy) {
        copySelectedText();
        event->accept();
        return;
    }

    QAbstractItemView::keyPressEvent(event);
}

int TableView::rowScrollPos(int row) const
{
    if (verticalScrollMode() == QAbstractItemView::ScrollPerItem)
        return row;

    return verticalHeader()->sectionPosition(row);
}

void TableView::updateRowsHeight()
{
    const int rowsHeight = (m_rowsHeight > 0) ? m_rowsHeight : defaultRowsHeight();

    verticalHeader()->setDefaultSectionSize(rowsHeight);
}

int TableView::defaultRowsHeight() const
{
    // As QHeaderView's default section size, by the current font and icon size
    const auto header = verticalHeader();
    const auto style = header->style();

    const int margin = 2 * style->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
    const int contentHeight = qMax(fontMetrics().height(), iconSize().height()) + margin;
    const int styleHeight =
            style->pixelMetric(QStyle::PM_HeaderDefaultSectionSizeVertical, nullptr, header);

    return qMax(contentHeight, styleHeight);
}
