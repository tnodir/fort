#ifndef PROGGENERALPAGE_H
#define PROGGENERALPAGE_H

#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <form/controls/clickguard.h>

#include "progbasepage.h"

QT_FORWARD_DECLARE_CLASS(QAbstractButton)

struct ProgramFileOptions;

class AppPathChecker;
class FileChangeField;
class GroupsSelector;
class LineEdit;
class NetworkPathField;
class PlainTextEdit;
class PublisherField;
class SpinCombo;
class SuspiciousFileField;
class VirusTotalField;

class ProgGeneralPage : public ProgBasePage
{
    Q_OBJECT

public:
    explicit ProgGeneralPage(ProgramEditController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "general-tab"; }

    void selectAction(App::Action action);
    void saveAction(App::Action action);
    void saveTimedAllow(int minutes);

    // Not by a click at a button just moved under the cursor
    bool canSaveByClick() const { return !m_clickGuard.isActive(); }

public slots:
    bool validateFields() const override;
    void fillApp(App &app) const override;
    void fillAppFile(App &app, ProgramFileOptions &opt) const;

protected slots:
    void onPageInitialize(const App &app) override;

    void onRetranslateUi() override;

private:
    enum class ApplyChildType : qint8 {
        Invalid = -1,
        ToChild = 0,
        ToSpecChild,
        FromParent,
    };

    enum ScheduleType : qint8 {
        ScheduleTimeIn = 0,
        ScheduleTimeAt,
    };

    void initializeFormFields(bool isSingleSelection = true);
    void initializePathField(bool isSingleSelection);
    void initializePublisherField(bool isSingleSelection);
    void initializeVirusTotalField();
    void initializeFileChangeField();
    void initializeNameField(bool isSingleSelection);
    void initializeNotesField(bool isSingleSelection);
    void initializeFocus();

    void retranslatePathPlaceholderText();
    void retranslateComboApplyChild();
    void retranslateScheduleAction();
    void retranslateScheduleType();
    void retranslateScheduleIn();
    void retranslateTimedMenuActions();
    void retranslateTimedAction(QToolButton *bt);

    void setupController();
    void setupPathChecker();

    void setupUi();
    QLayout *setupFormLayout();
    QLayout *setupPathLayout();
    QLayout *setupPublisherLayout();
    QLayout *setupNameLayout();
    QLayout *setupNotesLayout();
    QLayout *setupApplyChildGroupLayout();
    void setupCbApplyChild();
    QLayout *setupActionsLayout();
    void setupActionsGroup();
    QLayout *setupScheduleLayout();
    void setupCbSchedule();
    void setupComboScheduleType();
    void setupQuickActions();
    QToolButton *createQuickActionButton(App::Action action);
    void setupTimedMenu();
    void setupTimedMenuActions();
    void setupTimedAction();
    void setupTimedRemove();
    QToolButton *createTimedButton(const QString &iniKey);

    void updateWildcard();
    void updateApplyChild();
    void updateAppIconAndFileInfo();
    void updateAppIcon();
    void updateAppFileInfo();
    void updateTimedAction();
    void updateQuickActionsVisible();
    void updateScheduleVisible(bool checked);

    QAbstractButton *actionButton(App::Action action) const;
    App::Action checkedAction() const;
    App::Action timedActionType() const;

    void selectTimedMenuAction(int index);

    int timedActionMinutes(QToolButton *bt);
    void setTimedActionMinutes(QToolButton *bt, int minutes);

    void fillEditName();

    QString appFilePath() const;
    bool isSavedViewShown() const;
    QString maskFilePath() const;
    QString realMaskFilePath() const;
    QString checkableFilePath() const;
    bool isFileChecked(const QString &appPath) const;
    AppInfo appFileInfo() const;
    AppFileSnapshot savedFileSnapshot() const;
    App savedFileApp() const;

    bool isPathEditable() const;
    bool isPathValid() const;

    void onPathChanged();
    void emitExactPathChanged();
    void onPathChecked();
    void onWildcardSwitched();
    void onActionToggled(int id, bool checked);

    void setIconPath(const QString &iconPath);

    QIcon appIcon(bool isSingleSelection) const;

    void saveScheduleAction(App::Action actionType, int minutes);
    void saveTimedAction(App::Action action, App::Action nextAction, int minutes);

    void fillAppPath(App &app) const;
    void fillAppApplyChild(App &app) const;
    void fillAppEndTime(App &app) const;

private:
    bool m_isStoredName = false; // filled before the file's check

    // Since the buttons' moving by the file's late check
    ClickGuard m_clickGuard;

    AppPathChecker *m_pathChecker = nullptr;

    QLabel *m_labelEditPath = nullptr;
    PlainTextEdit *m_editPath = nullptr;
    QToolButton *m_btSelectFile = nullptr;
    QToolButton *m_btSwitchWildcard = nullptr;
    NetworkPathField *m_networkPathField = nullptr;
    QLabel *m_labelPublisher = nullptr;
    PublisherField *m_publisherField = nullptr;
    VirusTotalField *m_virusTotalField = nullptr;
    QLabel *m_labelFileChange = nullptr;
    FileChangeField *m_fileChangeField = nullptr;
    SuspiciousFileField *m_suspiciousFileField = nullptr;
    QLabel *m_labelEditName = nullptr;
    LineEdit *m_editName = nullptr;
    QToolButton *m_btGetName = nullptr;
    QLabel *m_labelEditNotes = nullptr;
    QString m_iconPath;
    PlainTextEdit *m_editNotes = nullptr;
    QToolButton *m_btSetIcon = nullptr;
    QToolButton *m_btDeleteIcon = nullptr;
    QCheckBox *m_cbApplyChild = nullptr;
    QComboBox *m_comboApplyChild = nullptr;
    GroupsSelector *m_btGroups = nullptr;
    QRadioButton *m_rbAllow = nullptr;
    QRadioButton *m_rbBlock = nullptr;
    QRadioButton *m_rbAsk = nullptr;
    QRadioButton *m_rbKillProcess = nullptr;
    QButtonGroup *m_btgActions = nullptr;

    QCheckBox *m_cbSchedule = nullptr;
    QComboBox *m_comboScheduleAction = nullptr;
    QComboBox *m_comboScheduleType = nullptr;
    SpinCombo *m_scScheduleIn = nullptr;
    QDateTimeEdit *m_dteScheduleAt = nullptr;

    QToolButton *m_btQuickAllow = nullptr;
    QToolButton *m_btQuickBlock = nullptr;
    QToolButton *m_btTimedAction = nullptr;
    QToolButton *m_btTimedRemove = nullptr;
    QToolButton *m_timedMenuOwner = nullptr; // transient
    QActionGroup *m_timedMenuActions = nullptr;
    QMenu *m_timedMenu = nullptr;
};

#endif // PROGGENERALPAGE_H
