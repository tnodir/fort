#include "traystatuswindow.h"

#include <QApplication>
#include <QCursor>
#include <QGridLayout>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QScreen>

#include <conf/firewallconf.h>
#include <driver/drivermanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <model/scenariolistmodel.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/myipfetcher.h>
#include <util/notifyicon.h>

#include "trayicon.h"

using namespace Fort;

namespace {

inline constexpr int popupShowDelayMsec = 150;
inline constexpr int popupHideDelayMsec = 350;

inline constexpr QSize iconSize(16, 16);

// Windows 11 22H2 sends NIN_POPUPOPEN at once, without the hover time
bool isPopupOpenedAtOnce()
{
    return QOperatingSystemVersion::current()
            >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 22621);
}

QString enabledText(bool enabled)
{
    return enabled ? TrayStatusWindow::tr("Enabled") : TrayStatusWindow::tr("Disabled");
}

QString driverText()
{
    const auto driverManager = Fort::driverManager();

    if (driverManager->isDeviceError()) {
        return driverManager->errorText();
    }

    return driverManager->isDeviceOpened() ? TrayStatusWindow::tr("Installed")
                                           : TrayStatusWindow::tr("Not Installed");
}

}

TrayStatusWindow::TrayStatusWindow(NotifyIcon *notifyIcon, QWidget *parent) :
    ToolTipWidget(parent), m_notifyIcon(notifyIcon)
{
    setupUi();
    setupTimers();
    setupNotifyIcon();
    setupMyIpFetcher();
}

void TrayStatusWindow::showPopupLater()
{
    m_hideTimer.stop();

    if (!isVisible()) {
        m_showTimer.start();
    }
}

void TrayStatusWindow::hidePopupLater()
{
    m_showTimer.stop();

    if (isVisible()) {
        m_hideTimer.start();
    }
}

void TrayStatusWindow::hidePopup()
{
    m_showTimer.stop();
    m_hideTimer.stop();

    hide();
}

void TrayStatusWindow::enterEvent(QEnterEvent *event)
{
    ToolTipWidget::enterEvent(event);

    m_hideTimer.stop();
}

void TrayStatusWindow::leaveEvent(QEvent *event)
{
    ToolTipWidget::leaveEvent(event);

    hidePopupLater();
}

void TrayStatusWindow::showPopup()
{
    updateState();
    updatePlacement();

    show();
}

void TrayStatusWindow::setupUi()
{
    auto layout = new QGridLayout();
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setHorizontalSpacing(10);

    m_labelTitle = ControlUtil::createLabel();
    m_labelTitle->setFont(GuiUtil::fontBold());

    layout->addWidget(m_labelTitle, 0, 0, 1, 3);

    setupRows(layout);

    setLayout(layout);

    setWindowFlags(Qt::ToolTip);
}

void TrayStatusWindow::setupRows(QGridLayout *layout)
{
    const auto boldFont = GuiUtil::fontBold(QFont::DemiBold);

    for (int i = 0; i < RowCount; ++i) {
        if (i == RowMyIp) {
            m_separatorMyIp = ControlUtil::createSeparator();
            layout->addWidget(m_separatorMyIp, layout->rowCount(), 0, 1, 3);
        }

        auto nameLabel = ControlUtil::createLabel();
        nameLabel->setFont(boldFont);

        auto iconLabel = ControlUtil::createIconLabel(iconSize);

        auto valueLabel = ControlUtil::createLabel();
        valueLabel->setFont(boldFont);

        const int row = layout->rowCount();
        layout->addWidget(nameLabel, row, 0, Qt::AlignTop);
        layout->addWidget(iconLabel, row, 1, Qt::AlignTop);
        layout->addWidget(valueLabel, row, 2);

        m_nameLabels[i] = nameLabel;
        m_iconLabels[i] = iconLabel;
        m_valueLabels[i] = valueLabel;
    }
}

void TrayStatusWindow::setupTimers()
{
    m_showTimer.setSingleShot(true);
    m_showTimer.setInterval(isPopupOpenedAtOnce() ? popupShowDelayMsec : 0);

    connect(&m_showTimer, &QTimer::timeout, this, &TrayStatusWindow::showPopup);

    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(popupHideDelayMsec);

    connect(&m_hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

void TrayStatusWindow::setupNotifyIcon()
{
    m_notifyIcon->setShowToolTip(false);

    connect(m_notifyIcon, &NotifyIcon::popupOpened, this, &TrayStatusWindow::showPopupLater);
    connect(m_notifyIcon, &NotifyIcon::popupClosed, this, &TrayStatusWindow::hidePopupLater);
    connect(m_notifyIcon, &NotifyIcon::activated, this, &TrayStatusWindow::hidePopup);
}

void TrayStatusWindow::setupMyIpFetcher()
{
    connect(myIpFetcher(), &MyIpFetcher::fetched, this, &TrayStatusWindow::onMyIpFetched);
}

void TrayStatusWindow::updateState()
{
    const FirewallConf &conf = Fort::conf();

    m_labelTitle->setText(QApplication::applicationDisplayName());

    const bool filterEnabled = conf.filterEnabled();
    setRow(RowFilter, tr("Filter"), enabledText(filterEnabled),
            filterEnabled ? ":/icons/tick.png" : ":/icons/cancel.png");

    setRow(RowDriver, tr("Driver"), driverText(), ":/icons/server_components.png");
    m_iconLabels[RowDriver]->setEnabled(driverManager()->isDeviceOpened());

    updateScenario();

    const int filterMode = conf.filterMode();
    setRow(RowFilterMode, tr("Filter Mode"), FirewallConf::filterModeNames().value(filterMode),
            FirewallConf::filterModeIconPaths().value(filterMode));

    const int blockTrafficIndex = conf.blockTrafficIndex();
    setRow(RowBlockTraffic, tr("Block Traffic"),
            FirewallConf::blockTrafficNames().value(blockTrafficIndex),
            FirewallConf::blockTrafficIconPaths().value(blockTrafficIndex));

    const bool snoozeAlerts = iniUser().progSnoozeAlerts();
    setRow(RowSnoozeAlerts, tr("Snooze Alerts"), enabledText(snoozeAlerts),
            TrayMenu::snoozeAlertsIconPath(snoozeAlerts));

    updateMyIp();
}

void TrayStatusWindow::updateScenario()
{
    const QString scenarioName = scenarioListModel()->activeScenarioName();
    const bool showScenario = !scenarioName.isEmpty();

    setRowVisible(RowScenario, showScenario);

    if (showScenario) {
        setRow(RowScenario, tr("Scenario"), scenarioName, ":/icons/luggage_brown.png");
    }
}

void TrayStatusWindow::updateMyIp()
{
    const bool showMyIp = iniUser().trayShowMyIp();

    m_separatorMyIp->setVisible(showMyIp);
    setRowVisible(RowMyIp, showMyIp);

    if (!showMyIp)
        return;

    myIpFetcher()->fetchIfExpired();

    setMyIpRow();
}

void TrayStatusWindow::onMyIpFetched()
{
    // The hidden window or row is updated on showing
    if (!m_valueLabels[RowMyIp]->isVisible())
        return;

    updateMyIp(); // requests the address again after its reset
    updatePlacement();
}

// Next to the icon, not covering it (an auto-hidden taskbar and the hidden icons' flyout are in
// the screen's work area), else to the cursor
void TrayStatusWindow::updatePlacement()
{
    QRect anchor = m_notifyIcon->geometry();
    if (anchor.isNull()) {
        anchor = QRect(QCursor::pos(), QSize(1, 1));
    }

    QScreen *screen = QGuiApplication::screenAt(anchor.center());
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }

    setScreen(screen);
    adjustSize();

    const QList<Qt::Edge> edges = {
        Qt::TopEdge,
        Qt::BottomEdge,
        Qt::LeftEdge,
        Qt::RightEdge,
    };

    move(popupRect(anchor, size(), edges, screen->availableGeometry()).topLeft());
}

void TrayStatusWindow::setRowVisible(StatusRow row, bool visible)
{
    m_nameLabels[row]->setVisible(visible);
    m_iconLabels[row]->setVisible(visible);
    m_valueLabels[row]->setVisible(visible);
}

void TrayStatusWindow::setRow(
        StatusRow row, const QString &name, const QString &value, const QString &iconPath)
{
    m_nameLabels[row]->setText(name);
    m_iconLabels[row]->setPixmap(IconCache::pixmap(iconPath, iconSize));
    m_valueLabels[row]->setText(value);
}

void TrayStatusWindow::setMyIpRow()
{
    const MyIpInfo &info = myIpFetcher()->info();

    setRow(RowMyIp, tr("My IP"), info.text(), info.flagIconPath());
}
