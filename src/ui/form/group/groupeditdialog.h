#ifndef GROUPEDITDIALOG_H
#define GROUPEDITDIALOG_H

#include <QDialog>

#include <conf/group.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QPushButton)

class Group;
class GroupsController;
class LineEdit;
class PlainTextEdit;
class RuleSelector;
class ScenarioInfo;
class TimePeriodSelector;

class GroupEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GroupEditDialog(GroupsController *ctrl, QWidget *parent = nullptr);

    GroupsController *ctrl() const { return m_ctrl; }

    bool isEmpty() const { return m_group.groupId == 0; }

    void initialize(const Group &group);

protected slots:
    void retranslateUi();

private:
    void initializeFocus();

    void setupController();

    // Takes the saved state, changed by the tray or a Scenario, unless it's edited
    void updateEnabled();

    void setupUi();
    QLayout *setupMainLayout();
    QLayout *setupNameLayout();
    QLayout *setupOptionsLayout();
    QLayout *setupButtons();

    bool save();
    bool saveGroup(Group &group);

    void fillGroup(Group &group) const;

private:
    bool m_enabledEdited = false;

    GroupsController *m_ctrl = nullptr;

    QLabel *m_labelName = nullptr;
    LineEdit *m_editName = nullptr;
    QLabel *m_labelNotes = nullptr;
    PlainTextEdit *m_editNotes = nullptr;
    QCheckBox *m_cbEnabled = nullptr;
    ScenarioInfo *m_scenarioInfo = nullptr;
    QCheckBox *m_cbExclusive = nullptr;
    QLabel *m_labelRule = nullptr;
    RuleSelector *m_ruleSelector = nullptr;
    TimePeriodSelector *m_periodSelector = nullptr;
    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    Group m_group;
};

#endif // GROUPEDITDIALOG_H
