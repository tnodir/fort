#ifndef OPTIONSPAGE_H
#define OPTIONSPAGE_H

#include "optbasepage.h"

class LabelSpinCombo;
class ScenarioInfo;

class OptionsPage : public OptBasePage
{
    Q_OBJECT

public:
    explicit OptionsPage(OptionsController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "options-tab"; }

    bool passwordEdited() const { return m_passwordEdited; }
    void setPasswordEdited(bool v) { m_passwordEdited = v; }

    bool virusTotalApiKeyEdited() const { return m_virusTotalApiKeyEdited; }
    void setVirusTotalApiKeyEdited(bool v) { m_virusTotalApiKeyEdited = v; }

    static LabelSpinCombo *createTimedOption(
            int seconds, const std::function<void(int value)> &onValueChanged);

    static void retranslateAutoLearnSeconds(LabelSpinCombo *c);

    static void retranslateFileChangeAsk(QLabel *label, QComboBox *c, int mode = -2);

    static void retranslateVirusTotalMode(QLabel *label, QComboBox *c, int mode = -2);

    static QLineEdit *createVirusTotalApiKeyEdit(const QString &apiKey);
    static void retranslateVirusTotalApiKey(QLabel *label, QLineEdit *c);

    // Returns false, if the key can't be encrypted: the error is shown, the former key stays
    static bool saveVirusTotalApiKey(IniOptions &ini, const QString &apiKey);

    static QString virusTotalLimitsText();

public slots:
    void onResetToDefault() override;

protected slots:
    void onAboutToSave() override;
    void onEditResetted() override;

    void onRetranslateUi() override;

private:
    void savePassword();

    void retranslateComboBlockTraffic();
    void retranslateComboFilterMode();
    void retranslateComboCmdLineMode();
    void retranslateTimedOptions();
    static void retranslateTimedOption(LabelSpinCombo *c);
    void retranslateEditPassword();
    void retranslatePasswordLock();
    void retranslateProgBox();
    void retranslateVirusTotalBox();

    void setupUi();
    QLayout *setupColumn1();
    QLayout *setupColumn2();

    void setupTrafficBox();
    QLayout *setupBlockTrafficLayout();
    QLayout *setupFilterModeLayout();
    void setupTimedOptions();
    void setupProtectionBox();
    QLayout *setupCmdLineModeLayout();
    QLayout *setupPasswordLayout();
    void setupEditPassword();
    void setupPasswordLock();
    void setupProgBox();
    void setupLogApp();
    QLayout *setupFileChangeAskLayout();
    void setupVirusTotalBox();
    QLayout *setupVirusTotalModeLayout();
    QLayout *setupVirusTotalApiKeyLayout();
    void setupUpdateBox();
    void setupLogsBox();

    void changeBlockTraffic(int index);
    void changeFilterMode(int index);
    void updateTrafficFlags();
    void updatePasswordLock();

private:
    bool m_passwordEdited : 1 = false;
    bool m_virusTotalApiKeyEdited : 1 = false;

    QGroupBox *m_gbTraffic = nullptr;
    QGroupBox *m_gbProtection = nullptr;
    QGroupBox *m_gbProg = nullptr;
    QGroupBox *m_gbVirusTotal = nullptr;
    QGroupBox *m_gbUpdate = nullptr;
    QGroupBox *m_gbLogs = nullptr;

    QCheckBox *m_cbFilterEnabled = nullptr;
    QLabel *m_labelBlockTraffic = nullptr;
    QComboBox *m_comboBlockTraffic = nullptr;
    QLabel *m_labelFilterMode = nullptr;
    QComboBox *m_comboFilterMode = nullptr;
    QCheckBox *m_cbGroupBlocked = nullptr;
    QCheckBox *m_cbSpeedLimiterEnabled = nullptr;
    QCheckBox *m_cbProxyEnabled = nullptr;
    ScenarioInfo *m_scenarioInfo = nullptr;
    LabelSpinCombo *m_lscFilterOffSeconds = nullptr;
    LabelSpinCombo *m_lscAutoLearnSeconds = nullptr;
    LabelSpinCombo *m_lscAskToConnectSeconds = nullptr;

    QCheckBox *m_cbBootFilter = nullptr;
    QCheckBox *m_cbStealthMode = nullptr;
    QCheckBox *m_cbNoServiceControl = nullptr;
    QLabel *m_labelCmdLineMode = nullptr;
    QComboBox *m_comboCmdLineMode = nullptr;
    QCheckBox *m_cbCheckPasswordOnUninstall = nullptr;
    QCheckBox *m_cbPassword = nullptr;
    QLineEdit *m_editPassword = nullptr;
    QToolButton *m_btPasswordLock = nullptr;

    QCheckBox *m_cbLogApp = nullptr;
    QCheckBox *m_cbRemoveLearntApps = nullptr;
    QCheckBox *m_cbPurgeOnMounted = nullptr;
    QLabel *m_labelFileChangeAsk = nullptr;
    QComboBox *m_comboFileChangeAsk = nullptr;

    QLabel *m_labelVirusTotalMode = nullptr;
    QComboBox *m_comboVirusTotalMode = nullptr;
    QLabel *m_labelVirusTotalApiKey = nullptr;
    QLineEdit *m_editVirusTotalApiKey = nullptr;
    QLabel *m_labelVirusTotalLimits = nullptr;

    QCheckBox *m_cbUpdateKeepCurrentVersion = nullptr;
    QCheckBox *m_cbUpdateAutoDownload = nullptr;
    QCheckBox *m_cbUpdateAutoInstall = nullptr;

    QCheckBox *m_cbLogDebug = nullptr;
    QCheckBox *m_cbLogConsole = nullptr;
    QCheckBox *m_cbTraceEvents = nullptr;
};

#endif // OPTIONSPAGE_H
