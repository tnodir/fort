#ifndef SETUPDNSPAGE_H
#define SETUPDNSPAGE_H

#include "setupbasepage.h"

class SetupDnsPage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupDnsPage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/dns.png"; }
    QString title() const override;

protected:
    QString descriptionText() const override;
    QStringList hintTexts() const override;

protected slots:
    void onAboutToSave() override;

    void onRetranslateUi() override;

private:
    void setupUi();
    void setupDnsFilterEnabled();
    QWidget *setupServersRow();

    void saveDnsFilterEnabled();
    void saveServers();

private:
    QLabel *m_labelNoService = nullptr;

    QCheckBox *m_cbDnsFilterEnabled = nullptr;
    QLabel *m_labelServers = nullptr;
    QComboBox *m_comboServers = nullptr;

    QLabel *m_labelNrptIgnored = nullptr;
};

#endif // SETUPDNSPAGE_H
