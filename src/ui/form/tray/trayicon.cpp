#include "trayicon.h"

#include <QApplication>
#include <QTimer>

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <driver/drivermanager.h>
#include <form/controls/nativewindow.h>
#include <form/prog/putoffalerts.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <stat/pendingconnmanager.h>
#include <theme/iniicon.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/osutil.h>
#include <util/window/widgetwindow.h>

#include "traycontroller.h"
#include "traystatuswindow.h"

using namespace Fort;

namespace {

inline constexpr QUuid trayIconBaseGuid(
        0x5a94ef15, 0x3c96, 0x4938, 0xad, 0xc6, 0x85, 0x81, 0x96, 0x96, 0xf4, 0xc6);

struct TrayIconInfo
{
    const char *iniKey;
    const char *iconPath;
};

// Indexed by FirewallConf::BlockTrafficType, the last one is for the disabled filtering
inline constexpr TrayIconInfo trayIconInfos[] = {
    { "tray/normal", ":/icons/fort.png" },
    { "tray/block_inet", ":/icons/fort_orange.png" },
    { "tray/block_lan", ":/icons/fort_orange.png" },
    { "tray/block_inet_lan", ":/icons/fort_red.png" },
    { "tray/block_all", ":/icons/fort_deny.png" },
    { "tray/disabled", ":/icons/fort_gray.png" },
};

inline constexpr int trayIconDisabledIndex = int(std::size(trayIconInfos)) - 1;

static_assert(FirewallConf::BlockTrafficAll + 1 == trayIconDisabledIndex);

bool checkAlertFilterMode(const FirewallConf &conf, const IniUser &iniUser)
{
    switch (conf.filterMode()) {
    case FirewallConf::ModeAutoLearn:
        return iniUser.progAlertWindowAutoLearn();
    case FirewallConf::ModeAskToConnect:
        return true;
    case FirewallConf::ModeBlockAll:
        return iniUser.progAlertWindowBlockAll();
    case FirewallConf::ModeAllowAll:
        return iniUser.progAlertWindowAllowAll();
    default:
        return false;
    }
}

}

TrayIcon::TrayIcon(QObject *parent) :
    NotifyIcon(trayIconBaseGuid, parent), m_ctrl(new TrayController(this))
{
    setupUi();
    setupController();

    connect(this, &NotifyIcon::activated, this, &TrayIcon::onTrayActivated);

    connect(this, &NotifyIcon::messageClicked, this, &TrayIcon::onTrayMessageClicked,
            Qt::QueuedConnection);

    connect(confManager(), &ConfManager::confChanged, this, &TrayIcon::onConfChanged);
    connect(confManager(), &ConfManager::iniUserChanged, this, &TrayIcon::onConfChanged);

    connect(confAppManager(), &ConfAppManager::appAlerted, this, &TrayIcon::onAppAlerted,
            Qt::QueuedConnection);
    connect(pendingConnManager(), &PendingConnManager::connChanged, this,
            &TrayIcon::onPendingConnChanged, Qt::QueuedConnection);

    connect(driverManager(), &DriverManager::isDeviceOpenedChanged, this,
            &TrayIcon::updateTrayIconShape);

    // The connections paused before the start
    QMetaObject::invokeMethod(this, &TrayIcon::onPendingConnChanged, Qt::QueuedConnection);
}

void TrayIcon::setStateIconPath(const QString &v)
{
    if (m_stateIconPath != v) {
        m_stateIconPath = v;
        emit stateIconPathChanged(v);
    }
}

void TrayIcon::onTrayActivated(NotifyIcon::ActivationReason reason, const QPoint &pos)
{
    if (WindowManager::activateModalWidget())
        return;

    m_menu->setPopupPos(pos);

    switch (reason) {
    case NotifyIcon::Trigger: {
        onTrayActivatedByTrigger();
    } break;
    case NotifyIcon::DoubleClick: {
        onTrayActivatedByClick(tray::DoubleClick);
    } break;
    case NotifyIcon::MiddleClick: {
        onTrayActivatedByClick(tray::MiddleClick);
    } break;
    case NotifyIcon::Context: {
        onTrayActivatedByClick(tray::RightClick);
    } break;
    }
}

void TrayIcon::onTrayMessageClicked()
{
    auto windowManager = Fort::windowManager();

    switch (m_lastTrayMessageType) {
    case tray::MessageNewVersion: {
        windowManager->showUpdatesWindow();
    } break;
    case tray::MessageZones: {
        windowManager->showZonesWindow();
    } break;
    case tray::MessageAlert: {
        windowManager->showProgramAlertWindow();
    } break;
    case tray::MessageProxyRelay: {
        windowManager->showProxiesWindow();
    } break;
    default:
        windowManager->showOptionsWindow();
    }
}

void TrayIcon::onConfChanged()
{
    updateTrayIconShape();
    updateClickActions();
    updateConnPaused(); // by the snoozed alerts
}

void TrayIcon::onAppAlerted(bool alerted)
{
    updateTrayIcon(alerted);

    if (alerted) {
        sendAlertMessage();
    }
}

void TrayIcon::onPendingConnChanged()
{
    showNewPendingConn();

    updateConnPaused();
}

void TrayIcon::showNewPendingConn()
{
    if (iniUser().progSnoozeAlerts())
        return;

    // The new pending connections are decided in the Alert Program window
    const qint64 lastConnId = pendingConnManager()->lastConnId();
    const bool isNewConn = (lastConnId > m_lastPendingConnId);

    m_lastPendingConnId = lastConnId;

    // The timed out ones may be not deleted yet
    if (isNewConn && !windowManager()->putOffAlerts()->oldestConnApp().isNull()) {
        windowManager()->showProgramAlertWindow(/*byUser=*/false);
    }
}

void TrayIcon::updateTrayIcon(bool alerted)
{
    setAlerted(alerted, m_connPaused);
}

void TrayIcon::updateConnPaused()
{
    const bool isShown = windowManager()->isWindowOpen(WindowProgramAlert);

    const bool connPaused = !isShown && !iniUser().progSnoozeAlerts()
            && !windowManager()->putOffAlerts()->oldestConnApp({}, /*withPutOff=*/true).isNull();

    setAlerted(m_alerted, connPaused);
}

void TrayIcon::setAlerted(bool alerted, bool connPaused)
{
    const bool wasAlerted = isAlerted();

    m_alerted = alerted;
    m_connPaused = connPaused;

    if (isAlerted() == wasAlerted)
        return;

    m_animatedAlert = false;

    if (isAlerted() && !iniUser().trayShowAlert())
        return;

    updateAlertTimer();
    updateTrayIconShape();
}

void TrayIcon::showTrayMessage(const QString &message, tray::MessageType type)
{
    m_lastTrayMessageType = type;

    showMessage(QGuiApplication::applicationDisplayName(), message);
}

void TrayIcon::setupController()
{
    connect(windowManager(), &WindowManager::windowVisibilityChanged, this,
            &TrayIcon::onWindowVisibilityChanged);

    connect(ctrl(), &TrayController::retranslateUi, m_menu, &TrayMenu::retranslateUi);
}

void TrayIcon::setupUi()
{
    m_menu = new TrayMenu(windowManager()->nativeWindow());

    connect(m_menu->actionByType(tray::ActionShowProgramsOrAlert), &QAction::triggered, this,
            &TrayIcon::showProgramsOrAlertWindow);

    onConfChanged();

    this->setToolTip(QApplication::applicationDisplayName());

    new TrayStatusWindow(this, windowManager()->nativeWindow());
}

void TrayIcon::sendAlertMessage()
{
    const auto &iniUser = Fort::iniUser();

    if (!checkAlertFilterMode(conf(), iniUser))
        return;

    // The alert's program is closed already by the user
    if (windowManager()->putOffAlerts()->alertAppId() == 0)
        return;

    if (iniUser.progNotifyMessage()) {
        showTrayMessage(tr("New program(s) request network access"), tray::MessageAlert);
    }

    if (iniUser.progAlertSound()) {
        OsUtil::playSound();
    }

    if (iniUser.progAlertWindowAutoShow() && !iniUser.progSnoozeAlerts()) {
        windowManager()->showProgramAlertWindow(/*byUser=*/false);
    }
}

void TrayIcon::updateAlertTimer()
{
    if (!iniUser().trayAnimateAlert()) {
        removeAlertTimer();
        return;
    }

    setupAlertTimer();

    m_animatedAlert = isAlerted();

    if (isAlerted()) {
        m_alertTimer->start();
    } else {
        m_alertTimer->stop();
    }
}

void TrayIcon::setupAlertTimer()
{
    if (m_alertTimer)
        return;

    m_alertTimer = new QTimer(this);
    m_alertTimer->setInterval(1000);

    connect(m_alertTimer, &QTimer::timeout, this, [&] {
        m_animatedAlert = !m_animatedAlert;
        updateTrayIconShape();
    });
}

void TrayIcon::removeAlertTimer()
{
    if (!m_alertTimer)
        return;

    delete m_alertTimer;
    m_alertTimer = nullptr;
}

void TrayIcon::updateTrayIconShape()
{
    m_driverFiltering = conf().filterEnabled() && driverManager()->isDeviceOpened();

    const int iconIndex = m_driverFiltering ? conf().blockTrafficIndex() : trayIconDisabledIndex;
    const TrayIconInfo &iconInfo = trayIconInfos[iconIndex];

    setStateIconPath(iconInfo.iconPath);

    m_trayIconPath = iniIcon().iconPath(iconInfo.iniKey, iconInfo.iconPath);

    const QIcon icon = getTrayIcon();

    this->setIcon(icon);

    const bool isDefault = (iconIndex == FirewallConf::BlockTrafficNone);

    windowManager()->taskbarButton().setApplicationBadge(isDefault ? QIcon() : icon);
}

QIcon TrayIcon::getTrayIcon() const
{
    if (!m_driverFiltering && iniUser().trayShowDisabled()) {
        return IconUtil::overlayIcon(m_trayIconPath, ":/icons/cancel.png");
    }

    if (isAlerted()) {
        const QString alertIconPath = ":/icons/error.png";

        return m_animatedAlert ? IconCache::icon(alertIconPath)
                               : IconUtil::overlayIcon(m_trayIconPath, alertIconPath);
    }

    return IconCache::icon(m_trayIconPath);
}

tray::ActionType TrayIcon::clickEventActionType(IniUser &iniUser, tray::ClickType clickType)
{
    const QString eventName = tray::clickNameByType(clickType);
    const QString actionName = iniUser.trayAction(eventName);

    const auto actionType = tray::actionTypeByName(actionName);
    return (actionType != tray::ActionNone) ? actionType
                                            : tray::defaultActionTypeByClick(clickType);
}

void TrayIcon::setClickEventActionType(
        IniUser &iniUser, tray::ClickType clickType, tray::ActionType actionType)
{
    const QString eventName = tray::clickNameByType(clickType);
    const QString actionName = tray::actionNameByType(actionType);

    iniUser.setTrayAction(eventName, actionName);
}

void TrayIcon::resetClickEventActionType(IniUser &iniUser, tray::ClickType clickType)
{
    const tray::ActionType actionType = tray::defaultActionTypeByClick(clickType);

    setClickEventActionType(iniUser, clickType, actionType);
}

void TrayIcon::updateClickActions()
{
    for (int i = 0; i < tray::ClickTypeCount; ++i) {
        m_clickActions[i] = clickActionFromIni(tray::ClickType(i));
    }
}

QAction *TrayIcon::clickAction(tray::ClickType clickType) const
{
    return m_clickActions[clickType];
}

QAction *TrayIcon::clickActionFromIni(tray::ClickType clickType) const
{
    const tray::ActionType actionType = clickEventActionType(iniUser(), clickType);

    return m_menu->actionByType(actionType);
}

void TrayIcon::processMouseClick(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    const auto clickType = tray::clickTypeByMouse(button, modifiers);

    m_menu->setPopupPos(QCursor::pos());

    onMouseClicked(clickType, /*menuShown=*/(clickType == tray::SingleClick));
}

void TrayIcon::onMouseClicked(tray::ClickType clickType, bool menuShown)
{
    QAction *action = clickAction(clickType);

    if (action) {
        if (menuShown && action->data().toInt() == tray::ActionShowTrayMenu) {
            return; // already shown
        }

        QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection);
    }

    if (menuShown) {
        // revert the default action: close context-menu
        m_menu->hideLater();
    }
}

void TrayIcon::onTrayActivatedByTrigger()
{
    const Qt::KeyboardModifiers modifiers = QApplication::queryKeyboardModifiers();
    const tray::ClickType clickType = (modifiers & Qt::ControlModifier) != 0
            ? tray::CtrlSingleClick
            : ((modifiers & Qt::AltModifier) != 0 ? tray::AltSingleClick : tray::SingleClick);

    if (clickAction(tray::DoubleClick)) {
        m_trayTriggered = true;
        QTimer::singleShot(QApplication::doubleClickInterval(), this, [=, this] {
            if (m_trayTriggered) {
                onTrayActivatedByClick(clickType);
            }
        });
    } else {
        onTrayActivatedByClick(clickType);
    }
}

void TrayIcon::onTrayActivatedByClick(tray::ClickType clickType)
{
    m_trayTriggered = false;

    onMouseClicked(clickType);
}

void TrayIcon::showProgramsOrAlertWindow()
{
    if (isAlerted()) {
        windowManager()->showProgramAlertWindow();
    } else {
        m_menu->actionByType(tray::ActionShowPrograms)->trigger();
    }
}

void TrayIcon::onWindowVisibilityChanged(WindowCode code, bool isVisible)
{
    switch (code) {
    case WindowPrograms: {
        updateTrayIcon(/*alerted=*/false);
    } break;
    case WindowProgramAlert: {
        // The programs closed without an answer are still alerted
        updateTrayIcon(/*alerted=*/!isVisible && confAppManager()->hasAskedAlerts());
        updateConnPaused();
    } break;
    }
}
