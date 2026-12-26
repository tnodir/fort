#ifndef CONNHISTORYWINDOW_H
#define CONNHISTORYWINDOW_H

#include <functional>

#include "connbasewindow.h"

QT_FORWARD_DECLARE_CLASS(QSplitter)
QT_FORWARD_DECLARE_CLASS(QStackedWidget)
QT_FORWARD_DECLARE_CLASS(QTabBar)

class ConnHistoryController;
class ConnHistoryFilterArea;
class ConnHistoryModel;
class HeaderButtons;
class HistoryModel;
class TrafHistoryGraph;
class TrafHistoryModel;

enum class TrafHistoryGroup : qint8;

class ConnHistoryWindow : public ConnBaseWindow
{
    Q_OBJECT

public:
    explicit ConnHistoryWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowConnHistory; }
    QString windowIconPath() const override { return ":/icons/report.png"; }
    QString helpSection() const override { return "connections-history"; }
    QString iniGroup() const override;

    ConnHistoryController *ctrl() const { return m_ctrl; }

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

    TableView *currentConnView() const override;
    const ConnRow &currentConnRow() const override;
    QString selectedRowsAsFilter() const override;

    void setupFilterActions(QMenu *menu) override;
    void setupRemoveActions(QMenu *menu) override;

    void setAppFilter(const App &app, const QString &appName) override;

private:
    enum HistoryTab : qint8 {
        TabConns = 0,
        TabTraffic,
    };

    void setupController();

    void retranslateUi();
    void retranslateTrafUnits();
    void retranslateTabRow();

    void setupUi();
    QLayout *setupHeader();
    void setupFilterArea();
    void setupRefresh();
    void setupTrafUnits();
    void setupTabRow();
    void setupRowCount();
    void setupTrafGroup();
    void setupGraphButton();
    void setupConnsView();
    void setupConnsHeader();
    void setupTrafView();
    void setupTrafHeader();
    void setupTrafGraph();
    void setupTrafSplitter();
    void setupHintLabel();
    void setupModel(HistoryModel *model, TableView *view);
    void setupHeaderConnections();
    void setupTotals();
    void setupCurrentRowChanged();

    ConnHistoryModel *connsModel() const { return m_connsModel; }
    TrafHistoryModel *trafModel() const { return m_trafModel; }

    bool isTrafTab() const;

    HistoryModel *currentModel() const;
    QWidget *currentPage() const;

    // The recorded name, else the address. Empty: no host or the other ones
    QString currentHostName() const;

    void activateTab(bool isShown);
    void onTabChanged();

    void setTrafGroup(TrafHistoryGroup group);
    void updateTrafGroup();

    void onGraphToggled(bool checked);

    void showTrafDetails();
    void showConns(const ConnRow &row);

    void clearHistory(const QString &confirmText, const std::function<void()> &clear);

    void updateFilter();
    void updateTrafUnit();
    void updateHistEnabled();
    void updateDbOpened();
    void updateHint();
    void updateTotals();
    void updateRowCount();
    QString rowCountText() const;
    void updateRowActions();
    void updateTabActions();

private:
    ConnHistoryController *m_ctrl = nullptr;
    ConnHistoryModel *m_connsModel = nullptr;
    TrafHistoryModel *m_trafModel = nullptr;

    QAction *m_actFilterHost = nullptr;
    QAction *m_actShowConns = nullptr;
    QAction *m_actRemoveApp = nullptr;
    ConnHistoryFilterArea *m_filterArea = nullptr;
    QToolButton *m_btRefresh = nullptr;
    QLabel *m_labelTrafUnits = nullptr;
    QComboBox *m_comboTrafUnit = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    QTabBar *m_tabBar = nullptr;
    QWidget *m_rowCountRow = nullptr;
    QLabel *m_labelRowCount = nullptr;
    QWidget *m_trafOptionsRow = nullptr;
    QLabel *m_labelTrafGroup = nullptr;
    QComboBox *m_comboTrafGroup = nullptr;
    QToolButton *m_btGraph = nullptr;
    QStackedWidget *m_stack = nullptr;
    TableView *m_connsView = nullptr;
    QSplitter *m_trafSplitter = nullptr;
    TableView *m_trafView = nullptr;
    TrafHistoryGraph *m_trafGraph = nullptr;
    QLabel *m_labelHint = nullptr;
    QLabel *m_labelTotals = nullptr;
};

#endif // CONNHISTORYWINDOW_H
