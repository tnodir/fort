#ifndef SCENARIOEDITDIALOG_H
#define SCENARIOEDITDIALOG_H

#include <QDialog>

#include <conf/scenario.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QPushButton)

class FirewallConf;
class GroupsSelector;
class LineEdit;
class PlainTextEdit;
class ScenariosController;

class ScenarioEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ScenarioEditDialog(ScenariosController *ctrl, QWidget *parent = nullptr);

    ScenariosController *ctrl() const { return m_ctrl; }

    bool isEmpty() const { return m_scenario.scenarioId == 0; }

    void initialize(const Scenario &scenario);

protected slots:
    void retranslateUi();

private:
    void initializeFlags();

    void setupController();

    void setupUi();
    QLayout *setupMainLayout();
    QLayout *setupNameLayout();
    QLayout *setupTrafficLayout();
    QLayout *setupProxyLayout();
    QLayout *setupGroupsLayout();
    QLayout *setupButtons();

    void updateProxyCombo();
    void onProxyRemoved(quint8 proxyId);

    // Takes the added and deleted Groups' bits, keeping the edited ones
    void updateGroups();
    void updateGroupsWarning();

    void confirmSave();
    void saveAndClose();
    bool save();

    void fillScenario(Scenario &scenario) const;
    void fillFlags(FirewallConf &conf) const;

private:
    ScenariosController *m_ctrl = nullptr;

    QLabel *m_labelName = nullptr;
    LineEdit *m_editName = nullptr;
    QLabel *m_labelNotes = nullptr;
    PlainTextEdit *m_editNotes = nullptr;
    QLabel *m_labelBlockTraffic = nullptr;
    QComboBox *m_comboBlockTraffic = nullptr;
    QLabel *m_labelFilterMode = nullptr;
    QComboBox *m_comboFilterMode = nullptr;
    QCheckBox *m_cbFilterLocals = nullptr;
    QCheckBox *m_cbFilterLocalNet = nullptr;
    QCheckBox *m_cbSpeedLimiterEnabled = nullptr;
    QCheckBox *m_cbProxyEnabled = nullptr;
    QLabel *m_labelProxy = nullptr;
    QComboBox *m_comboProxy = nullptr;
    QCheckBox *m_cbProxyAllPrograms = nullptr;
    QLabel *m_labelGroups = nullptr;
    GroupsSelector *m_btGroups = nullptr;
    QLabel *m_labelGroupsWarning = nullptr;
    QWidget *m_groupsWarning = nullptr;
    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    // The original values, to save the edited ones only
    Scenario m_scenario;
};

#endif // SCENARIOEDITDIALOG_H
