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
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/notifyicon.h>

using namespace Fort;

namespace {

inline constexpr int popupShowDelayMsec = 1000;
inline constexpr int popupHideDelayMsec = 350;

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

}

TrayStatusWindow::TrayStatusWindow(NotifyIcon *notifyIcon, QWidget *parent) :
    ToolTipWidget(parent), m_notifyIcon(notifyIcon)
{
    setupUi();
    setupTimers();
    setupNotifyIcon();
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

    layout->addWidget(m_labelTitle, 0, 0, 1, 2);

    setupRows(layout);

    setLayout(layout);

    setWindowFlags(Qt::ToolTip);
}

void TrayStatusWindow::setupRows(QGridLayout *layout)
{
    for (int i = 0; i < RowCount; ++i) {
        m_nameLabels[i] = ControlUtil::createLabel();
        m_valueLabels[i] = ControlUtil::createLabel();

        layout->addWidget(m_nameLabels[i], i + 1, 0);
        layout->addWidget(m_valueLabels[i], i + 1, 1);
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

void TrayStatusWindow::updateState()
{
    const FirewallConf &conf = Fort::conf();

    m_labelTitle->setText(QApplication::applicationDisplayName());

    setRowTexts(RowFilter, tr("Filter"), enabledText(conf.filterEnabled()));
    setRowTexts(RowDriver, tr("Driver"),
            driverManager()->isDeviceOpened() ? tr("Installed") : tr("Not Installed"));
    setRowTexts(RowFilterMode, tr("Filter Mode"),
            FirewallConf::filterModeNames().value(conf.filterMode()));
    setRowTexts(RowBlockTraffic, tr("Block Traffic"),
            FirewallConf::blockTrafficNames().value(conf.blockTrafficIndex()));
    setRowTexts(RowSnoozeAlerts, tr("Snooze Alerts"), enabledText(iniUser().progSnoozeAlerts()));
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

void TrayStatusWindow::setRowTexts(StatusRow row, const QString &name, const QString &value)
{
    m_nameLabels[row]->setText(name);
    m_valueLabels[row]->setText(value);
}
