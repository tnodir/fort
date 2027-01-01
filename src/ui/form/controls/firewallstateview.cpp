#include "firewallstateview.h"

#include <QGridLayout>
#include <QLabel>

#include <conf/firewallconf.h>
#include <driver/drivermanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <model/scenariolistmodel.h>
#include <util/guiutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

inline constexpr QSize iconSize(16, 16);

QString driverText()
{
    const auto driverManager = Fort::driverManager();

    if (driverManager->isDeviceError()) {
        return driverManager->errorText();
    }

    return driverManager->isDeviceOpened() ? FirewallStateView::tr("Installed")
                                           : FirewallStateView::tr("Not Installed");
}

}

FirewallStateView::FirewallStateView(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void FirewallStateView::setNamesWeight(QFont::Weight weight)
{
    const auto font = GuiUtil::fontBold(weight);

    for (const RowLabels &labels : std::as_const(m_rows)) {
        labels.name->setFont(font);
    }
}

void FirewallStateView::setRowsSpacing(int spacing)
{
    m_layout->setVerticalSpacing(spacing);
}

int FirewallStateView::addRow()
{
    const auto boldFont = GuiUtil::fontBold(QFont::DemiBold);

    auto nameLabel = ControlUtil::createLabel();
    nameLabel->setFont(boldFont);

    auto iconLabel = ControlUtil::createIconLabel(iconSize);

    auto valueLabel = ControlUtil::createLabel();
    valueLabel->setFont(boldFont);

    const int layoutRow = m_layout->rowCount();
    m_layout->addWidget(nameLabel, layoutRow, 0, Qt::AlignTop);
    m_layout->addWidget(iconLabel, layoutRow, 1, Qt::AlignTop);
    m_layout->addWidget(valueLabel, layoutRow, 2, Qt::AlignLeft);

    m_rows.append({ .name = nameLabel, .icon = iconLabel, .value = valueLabel });

    return m_rows.size() - 1;
}

QFrame *FirewallStateView::addSeparator()
{
    auto separator = ControlUtil::createSeparator();

    m_layout->addWidget(separator, m_layout->rowCount(), 0, 1, 3);

    return separator;
}

void FirewallStateView::setRow(
        int row, const QString &name, const QString &value, const QString &iconPath)
{
    const RowLabels &labels = m_rows[row];

    labels.name->setText(name);
    labels.icon->setPixmap(IconCache::pixmap(iconPath, iconSize));
    labels.value->setText(value);
}

void FirewallStateView::setRowVisible(int row, bool visible)
{
    const RowLabels &labels = m_rows[row];

    labels.name->setVisible(visible);
    labels.icon->setVisible(visible);
    labels.value->setVisible(visible);
}

void FirewallStateView::updateState()
{
    const FirewallConf &conf = Fort::conf();

    const bool filterEnabled = conf.filterEnabled();
    setRow(RowFilter, tr("Filter"), enabledText(filterEnabled),
            filterEnabled ? ":/icons/tick.png" : ":/icons/cancel.png");

    updateDriver();
    updateScenario();

    const int filterMode = conf.filterMode();
    setRow(RowFilterMode, tr("Filter Mode"), FirewallConf::filterModeNames().value(filterMode),
            FirewallConf::filterModeIconPaths().value(filterMode));

    const int blockTrafficIndex = conf.blockTrafficIndex();
    setRow(RowBlockTraffic, tr("Block Traffic"),
            FirewallConf::blockTrafficNames().value(blockTrafficIndex),
            FirewallConf::blockTrafficIconPaths().value(blockTrafficIndex));
}

QString FirewallStateView::enabledText(bool enabled)
{
    return enabled ? tr("Enabled") : tr("Disabled");
}

void FirewallStateView::setupUi()
{
    m_layout = new QGridLayout();
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setHorizontalSpacing(10);
    m_layout->setColumnStretch(2, 1);

    setLayout(m_layout);

    for (int i = 0; i < RowCount; ++i) {
        addRow();
    }
}

void FirewallStateView::updateDriver()
{
    setRow(RowDriver, tr("Driver"), driverText(), ":/icons/server_components.png");

    m_rows[RowDriver].icon->setEnabled(driverManager()->isDeviceOpened());
}

void FirewallStateView::updateScenario()
{
    const QString scenarioName = scenarioListModel()->activeScenarioName();
    const bool showScenario = !scenarioName.isEmpty();

    setRowVisible(RowScenario, showScenario);

    if (showScenario) {
        setRow(RowScenario, tr("Scenario"), scenarioName, ":/icons/luggage_brown.png");
    }
}
