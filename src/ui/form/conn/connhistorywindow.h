#ifndef CONNHISTORYWINDOW_H
#define CONNHISTORYWINDOW_H

#include <functional>

#include "connbasewindow.h"

QT_FORWARD_DECLARE_CLASS(QStackedWidget)

class ConnHistoryController;
class ConnHistoryFilterArea;
class ConnHistoryModel;
class HeaderButtons;
class HistoryModel;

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

    TableView *currentConnView() const override { return m_connsView; }
    const ConnRow &currentConnRow() const override;
    QString selectedRowsAsFilter() const override;

    void setupFilterActions(QMenu *menu) override;
    void setupRemoveActions(QMenu *menu) override;

    void setAppFilter(const App &app, const QString &appName) override;

private:
    void setupController();

    void retranslateUi();
    void retranslateTrafUnits();

    void setupUi();
    QLayout *setupHeader();
    void setupFilterArea();
    void setupRefresh();
    void setupTrafUnits();
    void setupHistEnabled();
    void setupConnsView();
    void setupConnsHeader();
    void setupHintLabel();
    void setupModel(HistoryModel *model, TableView *view);
    void setupHeaderConnections();
    void setupTotals();
    void setupCurrentRowChanged();

    ConnHistoryModel *connsModel() const { return m_connsModel; }


    void clearHistory(const QString &confirmText, const std::function<void()> &clear);

    void updateFilter();
    void updateTrafUnit();
    void updateHistEnabled();
    void updateDbOpened();
    void updateHint();
    void updateTotals();
    void updateRowActions();

private:
    ConnHistoryController *m_ctrl = nullptr;
    ConnHistoryModel *m_connsModel = nullptr;

    QAction *m_actFilterHost = nullptr;
    QAction *m_actRemoveApp = nullptr;
    ConnHistoryFilterArea *m_filterArea = nullptr;
    QToolButton *m_btRefresh = nullptr;
    QLabel *m_labelTrafUnits = nullptr;
    QComboBox *m_comboTrafUnit = nullptr;
    QToolButton *m_btHistEnabled = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    QStackedWidget *m_stack = nullptr;
    TableView *m_connsView = nullptr;
    QLabel *m_labelHint = nullptr;
    QLabel *m_labelTotals = nullptr;
};

#endif // CONNHISTORYWINDOW_H
