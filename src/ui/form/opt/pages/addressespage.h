#ifndef ADDRESSESPAGE_H
#define ADDRESSESPAGE_H

#include "optbasepage.h"

class AddressesArea;
class ScenarioInfo;

class AddressesPage : public OptBasePage
{
    Q_OBJECT

public:
    explicit AddressesPage(OptionsController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "ip-addresses-tab"; }

    static QString filterLocalsToolTip();

public slots:
    void onResetToDefault() override;

protected slots:
    void onRetranslateUi() override;

private:
    void retranslateEditLanPlaceholderText();

    void setupUi();
    QLayout *setupColumn1();
    QLayout *setupColumn2();

    void setupLanBox();
    void updateFilterLocalsFlags();
    void setupEditLanTextActions();

    void setupInetBox();

    AddressesArea *createAddressesArea(
            FirewallConf::AddressList addressList, const QString &iconPath);

    void updateUi();

    QList<AddressesArea *> addressesAreas() const;

private:
    QGroupBox *m_gbLan = nullptr;
    QGroupBox *m_gbInet = nullptr;

    QCheckBox *m_cbFilterLocals = nullptr;
    QCheckBox *m_cbFilterLocalNet = nullptr;
    ScenarioInfo *m_scenarioInfo = nullptr;
    AddressesArea *m_lanAddresses = nullptr;
    QAction *m_actAddLocalNetworks = nullptr;
    QAction *m_actRemoveLocalhost = nullptr;

    AddressesArea *m_allowInetAddresses = nullptr;
    AddressesArea *m_blockInetAddresses = nullptr;
};

#endif // ADDRESSESPAGE_H
