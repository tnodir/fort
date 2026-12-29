#ifndef PROGNETWORKPAGE_H
#define PROGNETWORKPAGE_H

#include <util/conf/filterlinetext.h>

#include "progbasepage.h"

class Conn;
class ListView;
class StringListModel;
class ZonesSelector;

class ProgNetworkPage : public ProgBasePage
{
    Q_OBJECT

public:
    explicit ProgNetworkPage(ProgramEditController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "network-filters-tab"; }

    // Adds the connection's filter
    void openConnFilterForm(const Conn &conn);

    static QString bindToolTip();

signals:
    void filterSaved();

public slots:
    void fillApp(App &app) const override;

protected slots:
    void onPageInitialize(const App &app) override;

    void onRetranslateUi() override;

private:
    void initializeSpeedLimitFields();
    void initializeFilters(bool isSingleSelection);

    void retranslateSpeedLimitFields();
    void retranslateProxyFields();
    void retranslateBindFields();
    void retranslateFilters();

    void setupUi();
    QLayout *setupZonesLayout();
    QLayout *setupSpeedLimitsLayout();
    void setupSpeedLimitsChanged();
    QLayout *setupProxyBindLayout();
    QLayout *setupProxyLayout();
    void setupProxyChanged();
    QLayout *setupBindLayout();
    void setupBindChanged();
    QLayout *setupFiltersHeaderLayout();
    void setupFilterListView();
    void setupFilterListViewChanged();

    void updateSpeedLimitCombos();
    void fillSpeedLimitCombos();
    void updateProxyCombo();
    void updateDefaultProxyItems();
    void updateBindCombo();

    int filterListCurrentIndex() const;

    void openFilterEditForm(const FilterLineText &lineText = {}, int row = -1);
    void editCurrentFilter();
    void moveCurrentFilter(int offset);
    void saveFilter(const QString &filterText, int row);

private:
    StringListModel *m_filterListModel = nullptr;

    QLabel *m_labelBlock = nullptr;
    QCheckBox *m_cbBlockInbound = nullptr;
    QCheckBox *m_cbBlockOutbound = nullptr;
    QCheckBox *m_cbBlockInet = nullptr;
    QCheckBox *m_cbBlockLan = nullptr;
    ZonesSelector *m_btZones = nullptr;
    QLabel *m_labelProxy = nullptr;
    QComboBox *m_comboProxy = nullptr;
    QToolButton *m_btProxies = nullptr;
    QLabel *m_labelBind = nullptr;
    QComboBox *m_comboBind = nullptr;
    QToolButton *m_btBinds = nullptr;
    QCheckBox *m_cbSpeedLimitIn = nullptr;
    QComboBox *m_comboSpeedLimitIn = nullptr;
    QCheckBox *m_cbSpeedLimitOut = nullptr;
    QComboBox *m_comboSpeedLimitOut = nullptr;
    QToolButton *m_btAddFilter = nullptr;
    QToolButton *m_btRemoveFilter = nullptr;
    QToolButton *m_btEditFilter = nullptr;
    QToolButton *m_btUpFilter = nullptr;
    QToolButton *m_btDownFilter = nullptr;
    ListView *m_filterListView = nullptr;
};

#endif // PROGNETWORKPAGE_H
