#include "prognetworkpage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QToolButton>

#include <common/fortconf.h>

#include <conf/app.h>
#include <conf/confmanager.h>
#include <conf/rule.h>
#include <form/controls/controlutil.h>
#include <form/controls/listview.h>
#include <form/controls/selector/zonesselector.h>
#include <form/dialog/dialogutil.h>
#include <form/rule/filtereditdialog.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/bindlistmodel.h>
#include <model/connlistmodel.h>
#include <model/proxylistmodel.h>
#include <model/speedlimitlistmodel.h>
#include <util/conf/confutil.h>
#include <util/model/stringlistmodel.h>

using namespace Fort;

namespace {

QComboBox *createComboSpeedLimit(QCheckBox *cb)
{
    auto c = ControlUtil::createComboBox();
    c->setMinimumWidth(140);
    c->setEnabled(false);

    QObject::connect(cb, &QCheckBox::toggled, c, &QComboBox::setEnabled);

    return c;
}

}

ProgNetworkPage::ProgNetworkPage(ProgramEditController *ctrl, QWidget *parent) :
    ProgBasePage(ctrl, parent), m_filterListModel(new StringListModel(this))
{
    setupUi();
}

void ProgNetworkPage::onPageInitialize(const App &app)
{
    m_cbBlockInbound->setChecked(app.blockInbound);
    m_cbBlockOutbound->setChecked(app.blockOutbound);
    m_cbBlockInet->setChecked(app.blockInet);
    m_cbBlockLan->setChecked(app.blockLan);
    m_btZones->setMask(app.zones.accept_mask);
    m_btZones->setUncheckedMask(app.zones.reject_mask);
    ControlUtil::selectComboBoxData(m_comboProxy, int(app.proxyId));
    ControlUtil::selectComboBoxData(m_comboBind, int(app.bindId));

    initializeSpeedLimitFields();
    initializeFilters(isSingleSelection());
}

void ProgNetworkPage::onRetranslateUi()
{
    m_labelBlock->setText(tr("Block:"));
    m_cbBlockInbound->setText(tr("In"));
    m_cbBlockInbound->setToolTip(tr("Block Inbound Connections"));
    m_cbBlockOutbound->setText(tr("Out"));
    m_cbBlockOutbound->setToolTip(tr("Block Outbound Connections"));
    m_cbBlockInet->setText(tr("Internet"));
    m_cbBlockInet->setToolTip(tr("Block Internet Traffic"));
    m_cbBlockLan->setText(tr("LAN"));
    m_cbBlockLan->setToolTip(tr("Block LAN Traffic\n\n"
                                "Applied only when 'Filter Local Network' is turned on"));
    m_btZones->retranslateUi();

    m_labelProxy->setText(tr("Proxy:"));
    m_comboProxy->setToolTip(Proxy::isSupported()
                    ? tr("Proxy: the connections that can't be proxied (QUIC, UDP by an "
                         "HTTP proxy) are blocked")
                    : ProxyListModel::unsupportedText());
    m_btProxies->setToolTip(tr("Proxies"));
    retranslateProxyFields();

    m_labelBind->setText(tr("Interface:"));
    m_comboBind->setToolTip(bindToolTip());
    m_btBinds->setToolTip(tr("Interfaces"));
    retranslateBindFields();

    m_cbSpeedLimitIn->setText(tr("Download:"));
    m_cbSpeedLimitOut->setText(tr("Upload:"));

    retranslateSpeedLimitFields();

    retranslateFilters();
}

void ProgNetworkPage::initializeSpeedLimitFields()
{
    const App &app = this->app();
    const FORT_SPEED_LIMIT_IDS speedLimits = app.speedLimits;

    m_cbSpeedLimitIn->setChecked(app.inLimitEnabled);
    m_cbSpeedLimitOut->setChecked(app.outLimitEnabled);

    ControlUtil::selectComboBoxData(m_comboSpeedLimitIn, int(speedLimits.in_limit_id));
    ControlUtil::selectComboBoxData(m_comboSpeedLimitOut, int(speedLimits.out_limit_id));
}

void ProgNetworkPage::initializeFilters(bool isSingleSelection)
{
    Rule rule;
    ConfUtil::parseAppFiltersText(app().filtersText, rule);

    m_filterListModel->setList(ConfUtil::splitAppFilters(rule.ruleText));

    m_btAddFilter->setEnabled(isSingleSelection);
    m_filterListView->setEnabled(isSingleSelection);
}

void ProgNetworkPage::retranslateSpeedLimitFields()
{
    const QString noLimitText = tr("No Limit");

    m_comboSpeedLimitIn->setItemText(0, noLimitText);
    m_comboSpeedLimitOut->setItemText(0, noLimitText);
}

void ProgNetworkPage::retranslateProxyFields()
{
    m_comboProxy->setItemText(1, ProxyListModel::noProxyText());

    updateDefaultProxyItems();
}

void ProgNetworkPage::retranslateBindFields()
{
    m_comboBind->setItemText(0, tr("Any Interface"));
}

void ProgNetworkPage::retranslateFilters()
{
    m_btAddFilter->setText(tr("Add Filter"));
    m_btRemoveFilter->setText(tr("Remove"));
    m_btEditFilter->setText(tr("Edit"));
    m_btUpFilter->setToolTip(tr("Move Up"));
    m_btDownFilter->setToolTip(tr("Move Down"));
}

void ProgNetworkPage::setupUi()
{
    // Speed Limits
    auto speedLimitsLayout = setupSpeedLimitsLayout();

    // Proxy, Bind
    auto proxyBindLayout = setupProxyBindLayout();

    // Zones
    auto zonesLayout = setupZonesLayout();

    // Filters Header
    auto filtersHeaderLayout = setupFiltersHeaderLayout();

    // Filter List View
    setupFilterListView();

    // Actions on filter list view's current changed
    setupFilterListViewChanged();

    // Main Layout
    auto layout = new QVBoxLayout();
    layout->addLayout(speedLimitsLayout);
    layout->addLayout(proxyBindLayout);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addLayout(zonesLayout);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addLayout(filtersHeaderLayout);
    layout->addWidget(m_filterListView, 1);

    this->setLayout(layout);
}

QLayout *ProgNetworkPage::setupZonesLayout()
{
    // Block
    m_labelBlock = ControlUtil::createLabel();

    // Block Inbound
    m_cbBlockInbound = ControlUtil::createCheckBox();
    m_cbBlockInbound->setObjectName("cbBlockInbound");

    // Block Outbound
    m_cbBlockOutbound = ControlUtil::createCheckBox();
    m_cbBlockOutbound->setObjectName("cbBlockOutbound");

    // Block Internet
    m_cbBlockInet = ControlUtil::createCheckBox();
    m_cbBlockInet->setObjectName("cbBlockInet");

    // Block LAN
    m_cbBlockLan = ControlUtil::createCheckBox();
    m_cbBlockLan->setObjectName("cbBlockLan");

    // Zones
    m_btZones = new ZonesSelector();
    m_btZones->setObjectName("btZones");
    m_btZones->setIsTristate(true);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_labelBlock);
    layout->addWidget(m_cbBlockInbound);
    layout->addWidget(m_cbBlockOutbound);
    layout->addWidget(m_cbBlockInet);
    layout->addWidget(m_cbBlockLan);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addWidget(m_btZones);
    layout->addStretch();

    return layout;
}

QLayout *ProgNetworkPage::setupSpeedLimitsLayout()
{
    // Download
    m_cbSpeedLimitIn =
            ControlUtil::createCheckBox(ConnListModel::trafficIconPath(/*inbound=*/true));
    m_cbSpeedLimitIn->setObjectName("cbSpeedLimitIn");
    m_comboSpeedLimitIn = createComboSpeedLimit(m_cbSpeedLimitIn);
    m_comboSpeedLimitIn->setObjectName("comboSpeedLimitIn");

    // Upload
    m_cbSpeedLimitOut =
            ControlUtil::createCheckBox(ConnListModel::trafficIconPath(/*inbound=*/false));
    m_cbSpeedLimitOut->setObjectName("cbSpeedLimitOut");
    m_comboSpeedLimitOut = createComboSpeedLimit(m_cbSpeedLimitOut);
    m_comboSpeedLimitOut->setObjectName("comboSpeedLimitOut");

    setupSpeedLimitsChanged();

    auto layout = ControlUtil::createHLayoutByWidgets({ m_cbSpeedLimitIn, m_comboSpeedLimitIn,
            ControlUtil::createVSeparator(), m_cbSpeedLimitOut, m_comboSpeedLimitOut,
            /*stretch*/ nullptr });

    return layout;
}

void ProgNetworkPage::setupSpeedLimitsChanged()
{
    updateSpeedLimitCombos();

    // Skip the queues' status updates
    Fort::speedLimitListModel()->connectColumnChanged(
            int(SpeedLimitListColumn::Name), this, [this] { updateSpeedLimitCombos(); });
}

QLayout *ProgNetworkPage::setupProxyBindLayout()
{
    // Proxy
    m_labelProxy = ControlUtil::createLabel();
    auto proxyLayout = setupProxyLayout();

    // Bind
    m_labelBind = ControlUtil::createLabel();
    auto bindLayout = setupBindLayout();

    auto layout = new QHBoxLayout();
    layout->addWidget(m_labelProxy);
    layout->addLayout(proxyLayout);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addWidget(m_labelBind);
    layout->addLayout(bindLayout);
    layout->addStretch();

    return layout;
}

QLayout *ProgNetworkPage::setupProxyLayout()
{
    m_comboProxy = ControlUtil::createComboBox();
    m_comboProxy->setObjectName("comboProxy");
    m_comboProxy->setMinimumWidth(120);
    m_comboProxy->setEnabled(Proxy::isSupported());

    setupProxyChanged();

    // Proxies Window
    m_btProxies = ControlUtil::createIconToolButton(
            ":/icons/link.png", [] { windowManager()->showProxiesWindow(); });
    m_btProxies->setObjectName("btProxies");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_comboProxy, m_btProxies }, /*margin=*/0);
    layout->setSpacing(0);

    return layout;
}

void ProgNetworkPage::setupProxyChanged()
{
    updateProxyCombo();

    // Skip the hosts' status updates
    Fort::proxyListModel()->connectColumnChanged(
            int(ProxyListColumn::Name), this, [this] { updateProxyCombo(); });

    // The Default Proxy switched from the tray
    connect(confManager(), &ConfManager::confChanged, this,
            &ProgNetworkPage::updateDefaultProxyItems);
}

QLayout *ProgNetworkPage::setupBindLayout()
{
    m_comboBind = ControlUtil::createComboBox();
    m_comboBind->setObjectName("comboBind");
    m_comboBind->setMinimumWidth(120);

    setupBindChanged();

    // Interfaces Window
    m_btBinds = ControlUtil::createIconToolButton(
            ":/icons/network_adapter.png", [] { windowManager()->showBindsWindow(); });
    m_btBinds->setObjectName("btBinds");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_comboBind, m_btBinds }, /*margin=*/0);
    layout->setSpacing(0);

    return layout;
}

void ProgNetworkPage::setupBindChanged()
{
    updateBindCombo();

    // Skip the interfaces' address updates
    Fort::bindListModel()->connectColumnChanged(
            int(BindListColumn::Name), this, [this] { updateBindCombo(); });
}

QLayout *ProgNetworkPage::setupFiltersHeaderLayout()
{
    m_btAddFilter = ControlUtil::createFlatToolButton(
            ":/icons/filter_add.png", [&] { openFilterEditForm(); });
    m_btAddFilter->setObjectName("btAddFilter");
    m_btRemoveFilter = ControlUtil::createFlatToolButton(
            ":/icons/delete.png", [&] { m_filterListModel->remove(filterListCurrentIndex()); });
    m_btRemoveFilter->setObjectName("btRemoveFilter");
    m_btEditFilter =
            ControlUtil::createFlatToolButton(":/icons/pencil.png", [&] { editCurrentFilter(); });
    m_btEditFilter->setObjectName("btEditFilter");
    m_btUpFilter = ControlUtil::createIconToolButton(
            ":/icons/bullet_arrow_up.png", [&] { moveCurrentFilter(-1); });
    m_btUpFilter->setObjectName("btUpFilter");
    m_btDownFilter = ControlUtil::createIconToolButton(
            ":/icons/bullet_arrow_down.png", [&] { moveCurrentFilter(1); });
    m_btDownFilter->setObjectName("btDownFilter");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_btAddFilter, m_btRemoveFilter,
            m_btEditFilter, ControlUtil::createVSeparator(), m_btUpFilter, m_btDownFilter,
            /*stretch*/ nullptr });

    return layout;
}

void ProgNetworkPage::setupFilterListView()
{
    m_filterListView = new ListView();
    m_filterListView->setObjectName("filterListView");
    m_filterListView->setFlow(QListView::TopToBottom);
    m_filterListView->setViewMode(QListView::ListMode);
    m_filterListView->setAlternatingRowColors(true);

    // A filter may be of several lines, more than the list shows
    m_filterListView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    // Don't enlarge the dialog by the list's size hint, but stretch the list with it
    m_filterListView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_filterListView->setMinimumHeight(40);

    m_filterListView->setModel(m_filterListModel);

    connect(m_filterListView, &ListView::doubleClicked, m_btEditFilter, &QToolButton::click);
}

void ProgNetworkPage::setupFilterListViewChanged()
{
    const auto refreshFilterListViewChanged = [&] {
        const bool filterSelected = (filterListCurrentIndex() >= 0);
        m_btRemoveFilter->setEnabled(filterSelected);
        m_btEditFilter->setEnabled(filterSelected);
        m_btUpFilter->setEnabled(filterSelected);
        m_btDownFilter->setEnabled(filterSelected);
    };

    refreshFilterListViewChanged();

    connect(m_filterListView, &ListView::currentIndexChanged, this, refreshFilterListViewChanged);
}

void ProgNetworkPage::updateSpeedLimitCombos()
{
    ControlUtil::refillComboBoxes({ m_comboSpeedLimitIn, m_comboSpeedLimitOut }, [&] {
        m_comboSpeedLimitIn->addItem(QString(), 0);
        m_comboSpeedLimitOut->addItem(QString(), 0);

        fillSpeedLimitCombos();

        retranslateSpeedLimitFields();
    });
}

void ProgNetworkPage::fillSpeedLimitCombos()
{
    const auto speedLimitListModel = Fort::speedLimitListModel();

    const int speedLimitsCount = speedLimitListModel->rowCount();
    for (int row = 0; row < speedLimitsCount; ++row) {
        const auto &speedLimitRow = speedLimitListModel->speedLimitRowAt(row);

        QComboBox *combo = speedLimitRow.inbound ? m_comboSpeedLimitIn : m_comboSpeedLimitOut;

        combo->addItem(SpeedLimitListModel::menuLabel(speedLimitRow), int(speedLimitRow.limitId));
    }
}

void ProgNetworkPage::updateProxyCombo()
{
    ControlUtil::refillComboBoxes({ m_comboProxy }, [&] {
        m_comboProxy->addItem(QString(), App::ProxyIdUnset);
        m_comboProxy->addItem(QString(), App::ProxyIdNone);
        m_comboProxy->addItem(QString(), App::ProxyIdDefault);

        Fort::proxyListModel()->addProxyItems(
                [&](const QString &name, int proxyId) { m_comboProxy->addItem(name, proxyId); });

        retranslateProxyFields();
    });
}

void ProgNetworkPage::updateDefaultProxyItems()
{
    m_comboProxy->setItemText(0, ProxyListModel::unsetProxyText());
    m_comboProxy->setItemText(2, ProxyListModel::defaultProxyText());
}

QString ProgNetworkPage::bindToolTip()
{
    return tr("Interface: the connections to and from the Internet go by this network\n"
              "interface only, else they're blocked.\n\n"
              "The program's DNS queries aren't bound: they're sent by the Windows DNS Client.\n\n"
              "It isn't used, when the program has a proxy.");
}

void ProgNetworkPage::updateBindCombo()
{
    ControlUtil::refillComboBoxes({ m_comboBind }, [&] {
        m_comboBind->addItem(QString(), 0);

        Fort::bindListModel()->addBindItems(
                [&](const QString &name, int bindId) { m_comboBind->addItem(name, bindId); });

        retranslateBindFields();
    });
}

void ProgNetworkPage::fillApp(App &app) const
{
    app.blockInbound = m_cbBlockInbound->isChecked();
    app.blockOutbound = m_cbBlockOutbound->isChecked();
    app.blockInet = m_cbBlockInet->isChecked();
    app.blockLan = m_cbBlockLan->isChecked();

    app.zones.accept_mask = m_btZones->mask();
    app.zones.reject_mask = m_btZones->uncheckedMask();

    app.proxyId = m_comboProxy->currentData().toUInt();
    app.bindId = m_comboBind->currentData().toUInt();

    app.inLimitEnabled = m_cbSpeedLimitIn->isChecked();
    app.outLimitEnabled = m_cbSpeedLimitOut->isChecked();

    app.speedLimits.in_limit_id = m_comboSpeedLimitIn->currentData().toUInt();
    app.speedLimits.out_limit_id = m_comboSpeedLimitOut->currentData().toUInt();

    // The filters' lines of the Network Filters' text
    Rule rule;
    ConfUtil::parseAppFiltersText(app.filtersText, rule);
    rule.ruleText = ConfUtil::joinAppFilters(m_filterListModel->list());

    app.filtersText = ConfUtil::appFiltersText(rule);
}

int ProgNetworkPage::filterListCurrentIndex() const
{
    return m_filterListView->currentRow();
}

void ProgNetworkPage::openFilterEditForm(const FilterLineText &lineText, int row)
{
    auto w = new FilterEditDialog(/*isRuleFilter=*/false, this);
    ControlUtil::deleteOnClose(w);

    connect(w, &FilterEditDialog::filterSaved, this, &ProgNetworkPage::saveFilter);

    w->initialize(lineText, row);

    DialogUtil::showDialog(w);
}

void ProgNetworkPage::openConnFilterForm(const Conn &conn)
{
    openFilterEditForm(FilterLineText(conn));
}

void ProgNetworkPage::editCurrentFilter()
{
    const int row = filterListCurrentIndex();
    if (row < 0)
        return;

    openFilterEditForm(m_filterListModel->list().at(row), row);
}

void ProgNetworkPage::moveCurrentFilter(int offset)
{
    const int row = filterListCurrentIndex();
    const int toRow = row + offset;

    if (m_filterListModel->canMove(row, toRow)) {
        m_filterListModel->move(row, toRow);
    }
}

void ProgNetworkPage::saveFilter(const QString &filterText, int row)
{
    if (row < 0) {
        row = m_filterListModel->rowCount();
        m_filterListModel->insert(filterText, row);
    } else {
        m_filterListModel->replace(filterText, row);
    }

    m_filterListView->setCurrentIndex(m_filterListModel->index(row));

    emit filterSaved();
}
