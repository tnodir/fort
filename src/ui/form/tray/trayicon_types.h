#ifndef TRAYICON_TYPES_H
#define TRAYICON_TYPES_H

#include <QString>

namespace tray {

enum ClickType : qint8 {
    SingleClick = 0,
    CtrlSingleClick,
    AltSingleClick,
    DoubleClick,
    MiddleClick,
    RightClick,
    ClickTypeCount
};

enum ActionType : qint8 {
    ActionNone = -1,
    ActionShowMain = 0,
    ActionShowPrograms,
    ActionShowProgramsOrAlert,
    ActionShowOptions,
    ActionShowTraffic,
    ActionShowConnections,
    ActionShowTrafficGraph,
    ActionShowActivity,
    ActionSwitchFilterEnabled,
    ActionSwitchSnoozeAlerts,
    ActionShowBlockTrafficMenu,
    ActionShowFilterModeMenu,
    ActionShowTrayMenu,
    ActionIgnore,
    ActionTypeCount
};

enum MessageType : qint8 {
    MessageOptions,
    MessageNewVersion,
    MessageZones,
    MessageAlert,
    MessageProxyRelay,
};

QString clickNameByType(ClickType clickType);

QString actionNameByType(ActionType actionType);
ActionType actionTypeByName(const QString &name);

ActionType defaultActionTypeByClick(ClickType clickType);

ClickType clickTypeByMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers);

}

#endif // TRAYICON_TYPES_H
