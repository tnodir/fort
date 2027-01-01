#ifndef SETUPFILECHECKSPAGE_H
#define SETUPFILECHECKSPAGE_H

#include "setupbasepage.h"

class SetupFileChecksPage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupFileChecksPage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/magnifier.png"; }
    QString title() const override;

protected:
    QString summaryText() const override;
    QString descriptionText() const override;
    QStringList hintTexts() const override;

protected slots:
    void onAboutToSave() override;

    void onRetranslateUi() override;

private:
    void setupController();

    void setupUi();
    void setupTrustedPublishers();
    void setupFileChangeAsk();
    void setupVirusTotalMode();
    void setupVirusTotalApiKey();

    void saveVirusTotalApiKey();

    // The trusted publishers aren't of the conf
    void onSaved();

private:
    QCheckBox *m_cbTrustWindows = nullptr;
    QCheckBox *m_cbTrustMicrosoft = nullptr;

    QLabel *m_labelFileChangeAsk = nullptr;
    QComboBox *m_comboFileChangeAsk = nullptr;

    QLabel *m_labelVirusTotal = nullptr;
    QLabel *m_labelVirusTotalMode = nullptr;
    QComboBox *m_comboVirusTotalMode = nullptr;
    QLabel *m_labelVirusTotalApiKey = nullptr;
    QLineEdit *m_editVirusTotalApiKey = nullptr;
};

#endif // SETUPFILECHECKSPAGE_H
