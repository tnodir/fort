#include "traystatuswindow.h"

#include <QApplication>
#include <QCursor>
#include <QFrame>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QScreen>

#include <form/controls/controlutil.h>
#include <form/controls/firewallstateview.h>
#include <fortglobal.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/net/myipfetcher.h>
#include <util/notifyicon.h>

#include "trayicon.h"

using namespace Fort;

namespace {

inline constexpr int popupShowDelayMsec = 150;
inline constexpr int popupHideDelayMsec = 350;

// Windows 11 22H2 sends NIN_POPUPOPEN at once, without the hover time
bool isPopupOpenedAtOnce()
{
    return QOperatingSystemVersion::current()
            >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 22621);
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
    m_labelTitle = ControlUtil::createLabel();
    m_labelTitle->setFont(GuiUtil::fontBold());

    setupStateView();

    auto layout = ControlUtil::createVLayoutByWidgets({ m_labelTitle, m_stateView });
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setAlignment(m_labelTitle, Qt::AlignLeft);

    setLayout(layout);

    setWindowFlags(Qt::ToolTip);
}

void TrayStatusWindow::setupStateView()
{
    m_stateView = new FirewallStateView();

    m_rowSnoozeAlerts = m_stateView->addRow();
    m_separatorMyIp = m_stateView->addSeparator();
    m_rowMyIp = m_stateView->addRow();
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
    m_labelTitle->setText(QApplication::applicationDisplayName());

    m_stateView->updateState();

    const bool snoozeAlerts = iniUser().progSnoozeAlerts();
    m_stateView->setRow(m_rowSnoozeAlerts, tr("Snooze Alerts"),
            FirewallStateView::enabledText(snoozeAlerts),
            TrayMenu::snoozeAlertsIconPath(snoozeAlerts));

    updateMyIp();
}

void TrayStatusWindow::updateMyIp()
{
    const bool showMyIp = iniUser().trayShowMyIp();

    m_separatorMyIp->setVisible(showMyIp);
    m_stateView->setRowVisible(m_rowMyIp, showMyIp);

    if (!showMyIp)
        return;

    myIpFetcher()->fetchIfExpired();

    setMyIpRow();
}

void TrayStatusWindow::onMyIpFetched()
{
    // The hidden window or row is updated on showing
    if (!m_separatorMyIp->isVisible())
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

void TrayStatusWindow::setMyIpRow()
{
    const MyIpInfo &info = myIpFetcher()->info();

    m_stateView->setRow(m_rowMyIp, tr("My IP"), info.text(), info.flagIconPath());
}
