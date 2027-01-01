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

signals:
    void blocklistChecked(); // by the user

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
    void setupDnsFilterEnabled();
    void setupServersRow(QBoxLayout *layout);
    void setupBlocklists();
    QCheckBox *createBlocklistCheckBox(const QString &sourceCode);

    void saveDnsFilterEnabled();
    void saveServers();
    void saveBlocklists();

    // Adds the checked lists' Zones and returns the edited bits
    quint32 editBlockZones(quint32 blockZones);

    void onSaved();

private:
    quint32 m_addedBlockZones = 0; // to download after the saving

    QLabel *m_labelNoService = nullptr;

    QCheckBox *m_cbDnsFilterEnabled = nullptr;
    QLabel *m_labelServers = nullptr;
    QComboBox *m_comboServers = nullptr;

    QWidget *m_blocklists = nullptr;
    QLabel *m_labelBlocklists = nullptr;
    QList<QCheckBox *> m_cbBlocklists; // of blocklists

    QLabel *m_labelNrptIgnored = nullptr;
};

#endif // SETUPDNSPAGE_H
