#ifndef ACTIVITYWINDOW_H
#define ACTIVITYWINDOW_H

#include <functional>
#include <optional>

#include <form/controls/formwindow.h>
#include <util/conf/conn.h>

QT_FORWARD_DECLARE_CLASS(QSplitter)

class ActivityController;
class ActivityGraph;
class ActivityTreeModel;
class AppInfoRow;
class HeaderButtons;
class LookupMenu;
class SearchField;
class TreeView;

class ActivityWindow : public FormWindow
{
    Q_OBJECT

public:
    explicit ActivityWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowActivity; }
    QString windowIconPath() const override { return ":/icons/pulse.png"; }
    QString helpSection() const override { return "activity"; }
    QString iniGroup() const override;

    ActivityController *ctrl() const { return m_ctrl; }

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

protected:
    // The model reads the DB only while the window is shown
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void setupController();

    void retranslateUi();

    void setupUi();
    QLayout *setupHeader();
    void setupEditSearch();
    void setupGroupByApps();
    void setupAllProcs();
    void setupExpandAll();
    void setupGraphButton();
    void setupTreeActivity();
    void setupTreeActivityExpand();
    std::optional<Conn> currentConn() const;
    void setupTreeActivityMenu();
    void setupTreeActivityMenuConnections();
    void setupFlowAction(QAction *action, const std::function<void(const Conn &conn)> &func);
    void setupTreeActivityHeader();
    void setupGraph();
    void setupSplitter();
    void setupAppInfoRow();
    void setupTreeActivityChanged();
    void updateTreeActivityExpanded();
    void onGraphToggled(bool checked);

    // Makes the removed current row's parent current, not its neighbor
    void leaveRemovedRows(const QModelIndex &parent, int first, int last);

private:
    ActivityController *m_ctrl = nullptr;

    SearchField *m_editSearch = nullptr;
    QCheckBox *m_cbGroupByApps = nullptr;
    QCheckBox *m_cbAllProcs = nullptr;
    QCheckBox *m_cbExpandAll = nullptr;
    QToolButton *m_btGraph = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    QAction *m_actAddProgram = nullptr;
    QAction *m_actCopyAsFilter = nullptr;
    LookupMenu *m_lookupMenu = nullptr;
    QAction *m_actFilterSim = nullptr;
    QAction *m_actFind = nullptr;
    TreeView *m_treeView = nullptr;
    ActivityGraph *m_graph = nullptr;
    QSplitter *m_splitter = nullptr;
    AppInfoRow *m_appInfoRow = nullptr;

    ActivityTreeModel *m_model = nullptr;
};

#endif // ACTIVITYWINDOW_H
