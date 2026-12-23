#pragma once

#include <QFocusEvent>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

#include <form/controls/tableview.h>
#include <hostinfo/hostinfocache.h>
#include <manager/translationmanager.h>
#include <model/connsearchmodel.h>
#include <stat/statconnmanager.h>

#include "tst_stat.h"

class ConnSelectionTest : public StatTest
{
    // Test interface
protected:
    void SetUp() override;

    void addConns(int count);

    void selectRows(const QVector<int> &rows);
    QVector<qint64> selectedIds() const;

    void sortByPort();
    void filterBlocked(Qt::CheckState checkState);

    void waitLoadedPart();
    void waitLoaded();

    void showView();
    void wheelDown();
    int currentRowPos() const { return m_view.rowViewportPosition(m_view.currentRow()); }

protected:
    QTemporaryDir m_tempDir;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    HostInfoCache m_hostInfoCache;
    TranslationManager m_translationManager;
    // The model reads by the manager's second DB connection
    StatConnManager m_connManager { m_tempDir.filePath("conn.db") };

    ConnSearchModel m_model;
    TableView m_view;
};

void ConnSelectionTest::SetUp()
{
    StatTest::SetUp();

    ASSERT_TRUE(m_tempDir.isValid());

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<HostInfoCache>(m_hostInfoCache);
    m_ioc.set<TranslationManager>(m_translationManager);
    m_ioc.set<StatConnManager>(m_connManager);
    m_connManager.setUp();

    ASSERT_TRUE(m_connManager.sqliteDb()->executeStr(
            "INSERT INTO app(app_id, path, creat_time) VALUES(1, 'app', 0);"));

    m_model.sort(int(ConnListColumn::Time), Qt::DescendingOrder);

    m_view.setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view.setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view.setModel(&m_model);
    m_view.keepSelectionByIds();
}

void ConnSelectionTest::addConns(int count)
{
    ASSERT_TRUE(m_connManager.sqliteDb()->executeStr(
            QString("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < %1)"
                    "INSERT INTO conn(app_id, conn_time, process_id, reason, blocked, inherited,"
                    "    inbound, ip_proto, local_port, remote_port, local_ip, remote_ip)"
                    "  SELECT 1, i, 1, 0, 0, 0, 0, 6, 1, i * 7919 % 65536, 1, 1 FROM n;")
                    .arg(count)));
}

void ConnSelectionTest::selectRows(const QVector<int> &rows)
{
    m_view.setCurrentIndex(m_model.index(rows.first(), 0));

    for (const int row : rows) {
        m_view.selectionModel()->select(
                m_model.index(row, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

QVector<qint64> ConnSelectionTest::selectedIds() const
{
    auto ids = m_model.idsByRows(m_view.selectedRows());
    std::sort(ids.begin(), ids.end());
    return ids;
}

void ConnSelectionTest::sortByPort()
{
    m_model.sort(int(ConnListColumn::RemotePort), Qt::AscendingOrder);

    ASSERT_TRUE(m_model.isScanning());
    ASSERT_EQ(m_model.rowCount(), 0);
}

void ConnSelectionTest::filterBlocked(Qt::CheckState checkState)
{
    ConnListFilter filter;
    filter.setFilterValue(ConnListFilter::FilterBlocked, checkState);

    m_model.setConnFilter(filter);

    ASSERT_TRUE(QTest::qWaitFor(
            [&] { return m_model.isFiltering() != filter.isEmpty() && !m_model.isScanning(); }));
}

void ConnSelectionTest::waitLoadedPart()
{
    ASSERT_TRUE(QTest::qWaitFor([&] { return m_model.rowCount() >= 10000; }));
    ASSERT_TRUE(m_model.isScanning());
}

void ConnSelectionTest::waitLoaded()
{
    ASSERT_TRUE(QTest::qWaitFor([&] { return !m_model.isScanning(); }));
}

void ConnSelectionTest::showView()
{
    m_view.setAttribute(Qt::WA_DontShowOnScreen);
    m_view.setUpdatesEnabled(false); // the cells' painting needs the other managers
    m_view.resize(600, 400);
    m_view.show();
}

void ConnSelectionTest::wheelDown()
{
    const QPointF pos(50, 50);
    const auto viewport = m_view.viewport();

    QWheelEvent event(pos, viewport->mapToGlobal(pos), {}, QPoint(0, -120), Qt::NoButton,
            Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(viewport, &event);
}

TEST_F(ConnSelectionTest, keepOnSort)
{
    constexpr int count = 12000;

    addConns(count);
    m_model.initialize();
    ASSERT_EQ(m_model.rowCount(), count);

    // Of the different loaded batches
    selectRows({ 10, 7000, 11999 });
    const auto ids = selectedIds();
    ASSERT_EQ(ids, QVector<qint64>({ 1, 5000, 11990 }));

    sortByPort();
    waitLoaded();

    EXPECT_EQ(m_model.rowCount(), count);
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(m_model.connRowAt(m_view.currentRow()).connId, 11990);
    EXPECT_EQ(m_view.selectionModel()->selectedRows().size(), ids.size());

    m_model.sort(int(ConnListColumn::RemotePort), Qt::DescendingOrder);
    EXPECT_EQ(selectedIds(), ids);

    m_model.sort(int(ConnListColumn::Time), Qt::DescendingOrder);
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(m_view.currentRow(), 10);
}

TEST_F(ConnSelectionTest, keepCurrentInPlaceOnSort)
{
    addConns(12000);
    m_model.initialize();
    m_view.setScrollToRestoredRow(false);
    showView();

    m_view.selectCell(6000);
    m_view.setScrollOffset(6000, -3);
    const auto ids = selectedIds();
    const int pos = currentRowPos();
    ASSERT_GT(pos, 0);

    // Loaded by batches, the order is changed while loading
    sortByPort();
    m_model.sort(int(ConnListColumn::RemotePort), Qt::DescendingOrder);
    waitLoaded();
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(currentRowPos(), pos);

    // Sorted in place
    const int row = m_view.currentRow();
    m_model.sort(int(ConnListColumn::RemotePort), Qt::AscendingOrder);
    EXPECT_NE(m_view.currentRow(), row);
    EXPECT_EQ(currentRowPos(), pos);

    // Reset
    m_model.sort(int(ConnListColumn::Time), Qt::AscendingOrder);
    EXPECT_EQ(m_view.currentRow(), 5999);
    EXPECT_EQ(currentRowPos(), pos);
}

TEST_F(ConnSelectionTest, keepOtherCurrentInPlaceOnResort)
{
    addConns(30000);
    m_model.initialize();
    m_view.setScrollToRestoredRow(false);
    showView();

    m_view.selectCell(15000);
    sortByPort();
    waitLoadedPart();

    // Another row is selected while loading, then the order is changed
    m_view.selectCell(5000);
    m_view.setScrollOffset(5000, -3);
    const auto ids = selectedIds();
    const int pos = currentRowPos();
    ASSERT_GT(pos, 0);

    m_model.sort(int(ConnListColumn::RemotePort), Qt::DescendingOrder);
    waitLoaded();
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(currentRowPos(), pos);
}

TEST_F(ConnSelectionTest, dontScrollBackAfterUser)
{
    addConns(30000);
    m_model.initialize();
    m_view.setScrollToRestoredRow(false);
    showView();

    m_view.selectCell(15000);
    const auto ids = selectedIds();

    sortByPort();
    waitLoadedPart();

    wheelDown();
    const auto scrollBar = m_view.verticalScrollBar();
    const int scrollY = scrollBar->value();
    ASSERT_GT(scrollY, 0);

    waitLoaded();
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(scrollBar->value(), scrollY);
}

TEST_F(ConnSelectionTest, dontScrollToHiddenCurrent)
{
    addConns(12000);
    m_model.initialize();
    m_view.setScrollToRestoredRow(false);
    showView();

    const auto scrollBar = m_view.verticalScrollBar();

    // Scrolled away from the current row
    m_view.selectCell(6000);
    const auto ids = selectedIds();
    scrollBar->setValue(0);

    m_model.sort(int(ConnListColumn::Time), Qt::AscendingOrder);
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(scrollBar->value(), 0);

    sortByPort();
    waitLoaded();
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(scrollBar->value(), 0);
}

TEST_F(ConnSelectionTest, keepHorizontalScrollOnSort)
{
    addConns(12000);
    m_model.initialize();
    showView();

    m_view.selectCell(6000);
    const auto ids = selectedIds();

    const auto scrollBar = m_view.horizontalScrollBar();
    const int scrollX = scrollBar->maximum();
    ASSERT_GT(scrollX, 0);
    scrollBar->setValue(scrollX);

    // Scrolled to the current row only vertically
    m_model.sort(int(ConnListColumn::Time), Qt::AscendingOrder);
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(scrollBar->value(), scrollX);
    EXPECT_GE(currentRowPos(), 0);
    EXPECT_LT(currentRowPos(), m_view.viewport()->height());

    // Loaded by batches
    sortByPort();
    waitLoaded();
    EXPECT_EQ(selectedIds(), ids);
    EXPECT_EQ(scrollBar->value(), scrollX);
}

TEST_F(ConnSelectionTest, keepHorizontalScrollOnKeyAfterSort)
{
    addConns(12000);
    m_model.initialize();
    showView();

    // The current cell is of a column scrolled into the view
    constexpr int column = int(ConnListColumn::Time);
    m_view.selectCell(6000, column);

    const auto scrollBar = m_view.horizontalScrollBar();
    const int scrollX = scrollBar->value();
    ASSERT_GT(scrollX, 0);

    // Reset
    m_model.sort(int(ConnListColumn::Time), Qt::AscendingOrder);
    int row = m_view.currentRow();
    QTest::keyClick(&m_view, Qt::Key_Down);
    EXPECT_EQ(m_view.currentIndex(), m_model.index(row + 1, column));
    EXPECT_EQ(scrollBar->value(), scrollX);

    // Loaded by batches
    sortByPort();
    waitLoaded();
    row = m_view.currentRow();
    QTest::keyClick(&m_view, Qt::Key_Up);
    EXPECT_EQ(m_view.currentIndex(), m_model.index(row - 1, column));
    EXPECT_EQ(scrollBar->value(), scrollX);

    // Another row after the reset
    m_view.selectRowOnReset(700);
    m_model.sort(int(ConnListColumn::Time), Qt::DescendingOrder);
    QTest::keyClick(&m_view, Qt::Key_Down);
    EXPECT_EQ(m_view.currentIndex(), m_model.index(701, column));
    EXPECT_EQ(scrollBar->value(), scrollX);
}

TEST_F(ConnSelectionTest, keepHorizontalScrollOnResetRow)
{
    addConns(1000);
    m_model.initialize();
    showView();

    m_view.selectCell(500);

    const auto scrollBar = m_view.horizontalScrollBar();
    const int scrollX = scrollBar->maximum();
    ASSERT_GT(scrollX, 0);
    scrollBar->setValue(scrollX);

    m_view.selectRowOnReset(700);
    m_model.sort(int(ConnListColumn::Time), Qt::AscendingOrder);
    EXPECT_EQ(m_view.currentRow(), 700);
    EXPECT_EQ(scrollBar->value(), scrollX);
    EXPECT_GE(currentRowPos(), 0);
    EXPECT_LT(currentRowPos(), m_view.viewport()->height());
}

TEST_F(ConnSelectionTest, dontScrollOnFilter)
{
    addConns(1000);
    ASSERT_TRUE(m_connManager.sqliteDb()->executeStr(
            "UPDATE conn SET blocked = 1 WHERE conn_id % 2 = 0;"));
    m_model.initialize();
    m_view.setScrollToRestoredRow(false);
    showView();

    m_view.selectCell(500);
    const auto ids = selectedIds();
    ASSERT_EQ(ids, QVector<qint64>({ 500 }));

    const auto scrollBar = m_view.verticalScrollBar();
    scrollBar->setValue(0);

    for (const auto checkState : { Qt::Checked, Qt::PartiallyChecked }) {
        filterBlocked(checkState);
        EXPECT_EQ(selectedIds(), ids);
        EXPECT_EQ(scrollBar->value(), 0);
    }
}

TEST_F(ConnSelectionTest, forgetFilteredOut)
{
    addConns(10);
    ASSERT_TRUE(m_connManager.sqliteDb()->executeStr(
            "UPDATE conn SET blocked = 1 WHERE conn_id % 2 = 0;"));
    m_model.initialize();

    const QVector<qint64> blockedIds = { 6 };

    // The refresh of the filtered rows changes nothing
    for (const bool isCacheChanged : { false, true }) {
        selectRows({ 3, 4 });
        ASSERT_EQ(selectedIds(), QVector<qint64>({ 6, 7 }));

        filterBlocked(Qt::Checked);
        ASSERT_EQ(m_model.rowCount(), 5);
        EXPECT_EQ(selectedIds(), blockedIds);

        if (isCacheChanged) {
            emit m_hostInfoCache.cacheChanged();
            EXPECT_EQ(selectedIds(), blockedIds);
        }

        filterBlocked(Qt::PartiallyChecked);
        ASSERT_EQ(m_model.rowCount(), 10);
        EXPECT_EQ(selectedIds(), blockedIds);
    }
}

TEST_F(ConnSelectionTest, forgetReusedIds)
{
    addConns(10);
    m_model.initialize();

    selectRows({ 5 });
    sortByPort();

    // Cleared before the selected row is loaded
    ASSERT_TRUE(m_connManager.sqliteDb()->executeStr("DELETE FROM conn;"));
    emit m_connManager.connCleared();

    addConns(10);
    emit m_connManager.connChanged();

    ASSERT_EQ(m_model.rowCount(), 10);
    EXPECT_TRUE(selectedIds().isEmpty());
}

TEST_F(ConnSelectionTest, forgetShiftedIds)
{
    addConns(10);
    m_model.initialize();

    selectRows({ 5 });
    emit m_connManager.connIdsShifted();

    ASSERT_EQ(m_model.rowCount(), 10);
    EXPECT_TRUE(selectedIds().isEmpty());
}

TEST_F(ConnSelectionTest, focusSelectsNothing)
{
    addConns(10);
    m_model.initialize();

    QFocusEvent focusIn(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
    QCoreApplication::sendEvent(&m_view, &focusIn);

    EXPECT_FALSE(m_view.currentIndex().isValid());

    m_view.selectAll();
    EXPECT_EQ(m_view.selectionModel()->selectedRows().size(), m_model.rowCount());
    EXPECT_EQ(m_view.currentRow(), 0);
}
