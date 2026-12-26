#ifndef PROGRAMSWINDOW_H
#define PROGRAMSWINDOW_H

#include <utility>

#include <conf/app.h>
#include <form/controls/formwindow.h>

QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QVBoxLayout)

class AppInfoRow;
class AppListModel;
class GroupsSelector;
class HeaderButtons;
class ProgramEditController;
class ProgramEditDialog;
class ProgramsController;
class SearchField;
class TableView;

struct AppRow;
struct GroupRow;

class ProgramsWindow : public FormWindow
{
    Q_OBJECT

public:
    explicit ProgramsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowPrograms; }
    QString windowIconPath() const override { return ":/icons/application.png"; }
    QString helpSection() const override { return "programs-window"; }
    QString iniGroup() const override;

    ProgramsController *ctrl() const { return m_ctrl; }
    AppListModel *appListModel() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    void onWindowClosed() override;

    bool editProgramByPath(const QString &appPath);

    static ProgramEditDialog *openProgramByPath(
            const QString &appPath, qint64 appId, FormWindow *parentForm);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void setupController();

    void retranslateUi();
    void retranslateTimerMenuActions();

    void setupUi();
    QLayout *setupHeader();
    QLayout *setupToolbarButtonsLayout();
    void setupEditMenu();
    void setupEditMenuStateActions(QMenu *menu);
    void setupEditMenuProgramActions(QMenu *menu);
    void setupEditMenuAssignActions(QMenu *menu);
    void setupEditMenuPathActions(QMenu *menu);
    void setupEditMenuAlertActions(QMenu *menu);
    void setupEditMenuMiscActions(QMenu *menu);
    void setupEditMenuConnections();
    void setupTimerMenuActions();
    void setupGroupsMenu(QMenu *menu);
    void updateGroupsMenu();
    std::pair<quint32, quint32> selectedAppsGroupsMasks(const QVector<qint64> &appIdList) const;
    QCheckBox *createGroupMenuCheckBox(const QVector<qint64> &appIdList, const GroupRow &groupRow,
            std::pair<quint32, quint32> masks);
    void selectRuleForSelectedApps();
    void setupProxyMenu(QMenu *menu);
    void updateProxyMenu();
    int selectedAppsCommonProxyId(const QVector<qint64> &appIdList) const;
    void addProxyMenuAction(const QString &text, quint8 proxyId, int commonProxyId);
    void setupEditSearch();
    void setupFilter();
    void setupFilterCheckBoxes();
    void setupFilterGroups();
    void setupFilterClear();
    QLayout *setupSortStatesLayout();
    void setupTableApps();
    void setupTableAppsHeader();
    void setupAppInfoRow();
    void setupTableAppsChanged();
    void refreshTableAppsChanged();

    void onSortStateClicked(int sortState);
    void updateSortStateCounts();

    void addNewProgram();
    void addNewWildcard();
    void editSelectedPrograms();
    void openAppConnsWindow();

    bool checkAppEditFormOpened() const;
    void openAppEditForm(const App &app, const QVector<qint64> &appIdList = {});

    struct OpenAppEditDialogArgs
    {
        const App &app;
        const QVector<qint64> &appIdList;
        FormWindow *parentForm = nullptr;
        ProgramEditDialog *&dialog;
    };

    static void openAppEditDialog(const OpenAppEditDialogArgs &a);

    void updateSelectedApps(App::Action action);
    void deleteSelectedApps();

    void deleteAlertedApps();
    void clearAlerts();

    int appListCurrentIndex() const;
    const AppRow &appListCurrentRow() const;
    QString appListCurrentPath() const;

    QStringList getAppListNames(const QVector<qint64> &appIdList, int maxCount = 4) const;

    QVector<qint64> selectedAppIdList() const;

private:
    ProgramsController *m_ctrl = nullptr;

    QMenu *m_timerMenu = nullptr;
    QActionGroup *m_timerMenuActions = nullptr;
    QMenu *m_groupsMenu = nullptr;
    QVBoxLayout *m_groupsMenuLayout = nullptr;
    QAction *m_actSelectRule = nullptr;
    QMenu *m_proxyMenu = nullptr;
    QActionGroup *m_proxyMenuActions = nullptr;
    QAction *m_actAllowApp = nullptr;
    QAction *m_actBlockApp = nullptr;
    QAction *m_actAskApp = nullptr;
    QAction *m_actKillApp = nullptr;
    QAction *m_actAddApp = nullptr;
    QAction *m_actAddWildcard = nullptr;
    QAction *m_actEditApp = nullptr;
    QAction *m_actRemoveApp = nullptr;
    QAction *m_actAppCopyPath = nullptr;
    QAction *m_actAppOpenFolder = nullptr;
    QAction *m_actAppConns = nullptr;
    QAction *m_actReviewAlerts = nullptr;
    QAction *m_actDeleteAlertedApps = nullptr;
    QAction *m_actClearAlerts = nullptr;
    QAction *m_actPurgeApps = nullptr;
    QAction *m_actFindApps = nullptr;
    QPushButton *m_btEdit = nullptr;
    QToolButton *m_btAllowApp = nullptr;
    QToolButton *m_btBlockApp = nullptr;
    QToolButton *m_btAskApp = nullptr;
    QToolButton *m_btRemoveApp = nullptr;
    SearchField *m_editSearch = nullptr;
    QPushButton *m_btFilter = nullptr;
    QToolButton *m_btClearFilter = nullptr;
    QCheckBox *m_cbFilterAlerted = nullptr;
    QCheckBox *m_cbFilterWildcard = nullptr;
    QCheckBox *m_cbFilterParked = nullptr;
    QCheckBox *m_cbFilterAsk = nullptr;
    QCheckBox *m_cbFilterKillProcess = nullptr;
    QCheckBox *m_cbFilterObsolete = nullptr;
    QCheckBox *m_cbFilterSystem = nullptr;
    GroupsSelector *m_btFilterGroups = nullptr;
    QToolButton *m_btSortAllowed = nullptr;
    QToolButton *m_btSortBlocked = nullptr;
    QToolButton *m_btSortAsked = nullptr;
    QToolButton *m_btSortAlerted = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    TableView *m_appListView = nullptr;
    AppInfoRow *m_appInfoRow = nullptr;

    ProgramEditDialog *m_formAppEdit = nullptr;
};

#endif // PROGRAMSWINDOW_H
