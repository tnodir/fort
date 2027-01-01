#ifndef OVERVIEWWINDOW_H
#define OVERVIEWWINDOW_H

#include <form/controls/formwindow.h>

QT_FORWARD_DECLARE_CLASS(QStackedWidget)

class FirewallStateView;
class OverviewController;
class OverviewModel;
class TableView;

class OverviewWindow : public FormWindow
{
    Q_OBJECT

public:
    explicit OverviewWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowOverview; }
    QString windowIconPath() const override { return ":/icons/info_rhombus.png"; }
    QString helpSection() const override { return "overview-window"; }
    QString iniGroup() const override;

    OverviewController *ctrl() const { return m_ctrl; }
    OverviewModel *overviewModel() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

private:
    void setupController();
    void setupStateChanged();
    void setupProblemsChanged();

    void retranslateUi();

    void setupUi();
    QLayout *setupHeader();
    void setupStateView();
    void setupStackProblems();
    void setupTableProblems();
    QWidget *setupNoProblems();

private:
    OverviewController *m_ctrl = nullptr;

    FirewallStateView *m_stateView = nullptr;
    QStackedWidget *m_stackProblems = nullptr;
    TableView *m_problemsView = nullptr;
    QWidget *m_noProblems = nullptr;
    QLabel *m_labelNoProblems = nullptr;
};

#endif // OVERVIEWWINDOW_H
