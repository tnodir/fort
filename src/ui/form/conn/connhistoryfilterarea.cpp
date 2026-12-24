#include "connhistoryfilterarea.h"

#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <util/net/netformatutil.h>

#include "flagmenu.h"

ConnHistoryFilterArea::ConnHistoryFilterArea(QWidget *parent) : ConnBaseFilterArea(parent)
{
    setupUi();
}

void ConnHistoryFilterArea::resetApp()
{
    appBox()->setChecked(false);

    onFilterEdited();
}

void ConnHistoryFilterArea::setHostName(const QString &hostName)
{
    m_hostName = hostName;

    checkRowBox(m_cbHost, NetFormatUtil::hostToAddressText(hostName));

    onFilterEdited();
}

void ConnHistoryFilterArea::resetHostName()
{
    m_cbHost->setChecked(false);

    onFilterEdited();
}

void ConnHistoryFilterArea::setInbound(bool inbound)
{
    directionMenu()->setCheckState(inbound ? Qt::Checked : Qt::Unchecked);

    onFilterEdited();
}

void ConnHistoryFilterArea::setOnlyOpenedEnabled(bool v)
{
    m_cbOnlyOpened->setEnabled(v);

    updateFilterIcon();
}

void ConnHistoryFilterArea::retranslateUi()
{
    ConnBaseFilterArea::retranslateUi();

    m_cbOnlyOpened->setText(tr("Only opened connections"));

    // By the HistoryPeriod
    const QStringList periodNames = { tr("Today"), tr("Last 24 hours"), tr("Last 7 days"),
        tr("Last 30 days"), tr("Last year"), tr("All time") };
    Q_ASSERT(periodNames.size() == int(HistoryPeriod::Count));

    ControlUtil::setComboBoxTexts(m_comboPeriod, periodNames, int(m_filter.period));
    m_comboPeriod->setToolTip(tr("Period"));
}

void ConnHistoryFilterArea::setupUi()
{
    setupOnlyOpened();
    m_cbHost = createRowBox(":/icons/hostname.png", "cbHost");

    setupFilterButton({ m_cbOnlyOpened }, { m_cbHost });
    setupDirectionMenu();
    setupPeriod();

    auto layout = ControlUtil::createHLayoutByWidgets(
            { filterButton(), ControlUtil::createMenuToolButton(directionMenu()) }, /*margin=*/0);

    this->setLayout(layout);

    updateFilterIcon();
}

void ConnHistoryFilterArea::setupOnlyOpened()
{
    m_cbOnlyOpened = ControlUtil::createCheckBox(":/icons/connect.png");
    m_cbOnlyOpened->setObjectName("cbOnlyOpened");
    connect(m_cbOnlyOpened, &QCheckBox::clicked, this, [&] { onFilterEdited(); });
}

void ConnHistoryFilterArea::setupPeriod()
{
    m_comboPeriod =
            ControlUtil::createComboBox(QStringList(), [&](int /*index*/) { onFilterEdited(); });
    m_comboPeriod->setObjectName("comboPeriod");
    m_comboPeriod->setMinimumWidth(100);
}

bool ConnHistoryFilterArea::updateFilter()
{
    ConnHistoryFilter filter;
    filter.onlyOpened = m_cbOnlyOpened->isChecked();
    filter.period = HistoryPeriod(m_comboPeriod->currentIndex());
    filter.inboundState = directionMenu()->checkState();
    filter.hostName = m_cbHost->isChecked() ? m_hostName : QString();
    filter.app = checkedApp();

    if (m_filter == filter)
        return false;

    m_filter = filter;

    return true;
}

bool ConnHistoryFilterArea::isMenuFiltered() const
{
    const bool isOnlyOpened =
            m_cbOnlyOpened->isChecked() && m_cbOnlyOpened->isEnabledTo(filterButton()->menu());

    return isOnlyOpened || ConnBaseFilterArea::isMenuFiltered() || m_cbHost->isChecked();
}

void ConnHistoryFilterArea::resetMenuFilters()
{
    ConnBaseFilterArea::resetMenuFilters();

    m_cbOnlyOpened->setChecked(false);
    m_cbHost->setChecked(false);
}
