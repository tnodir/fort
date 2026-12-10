#include "trayicon_types.h"

#include <QHash>

namespace {

const QString eventSingleClick = QStringLiteral("singleClick");
const QString eventCtrlSingleClick = QStringLiteral("ctrlSingleClick");
const QString eventAltSingleClick = QStringLiteral("altSingleClick");
const QString eventDoubleClick = QStringLiteral("doubleClick");
const QString eventMiddleClick = QStringLiteral("middleClick");
const QString eventRightClick = QStringLiteral("rightClick");

const QString actionShowMain = QStringLiteral("Main");
const QString actionShowPrograms = QStringLiteral("Programs");
const QString actionShowProgramsOrAlert = QStringLiteral("ProgramsOrAlert");
const QString actionShowOptions = QStringLiteral("Options");
const QString actionShowTraffic = QStringLiteral("Traffic");
const QString actionShowConnections = QStringLiteral("Connections");
const QString actionShowTrafficGraph = QStringLiteral("TrafficGraph");
const QString actionShowActivity = QStringLiteral("Activity");
const QString actionSwitchFilterEnabled = QStringLiteral("FilterEnabled");
const QString actionSwitchSnoozeAlerts = QStringLiteral("SnoozeAlerts");
const QString actionShowBlockTrafficMenu = QStringLiteral("BlockTrafficMenu");
const QString actionShowFilterModeMenu = QStringLiteral("FilterModeMenu");
const QString actionShowTrayMenu = QStringLiteral("TrayMenu");
const QString actionIgnore = QStringLiteral("Ignore");

}

namespace tray {

QString clickNameByType(tray::ClickType clickType)
{
    switch (clickType) {
    case tray::SingleClick:
        return eventSingleClick;
    case tray::CtrlSingleClick:
        return eventCtrlSingleClick;
    case tray::AltSingleClick:
        return eventAltSingleClick;
    case tray::DoubleClick:
        return eventDoubleClick;
    case tray::MiddleClick:
        return eventMiddleClick;
    case tray::RightClick:
        return eventRightClick;
    default:
        return QString();
    }
}

QString actionNameByType(tray::ActionType actionType)
{
    static const QString actionNames[] = {
        actionShowMain,
        actionShowPrograms,
        actionShowProgramsOrAlert,
        actionShowOptions,
        actionShowTraffic,
        actionShowConnections,
        actionShowTrafficGraph,
        actionShowActivity,
        actionSwitchFilterEnabled,
        actionSwitchSnoozeAlerts,
        actionShowBlockTrafficMenu,
        actionShowFilterModeMenu,
        actionShowTrayMenu,
        actionIgnore,
    };

    if (actionType > tray::ActionNone && actionType < tray::ActionTypeCount) {
        return actionNames[actionType];
    }

    return {};
}

tray::ActionType actionTypeByName(const QString &name)
{
    static const QHash<QString, tray::ActionType> actionTypeNamesMap = {
        { actionShowMain, tray::ActionShowMain },
        { QStringLiteral("Home"), tray::ActionShowMain }, // COMPAT: v3.21.1
        { actionShowPrograms, tray::ActionShowPrograms },
        { actionShowProgramsOrAlert, tray::ActionShowProgramsOrAlert },
        { actionShowOptions, tray::ActionShowOptions },
        { actionShowTraffic, tray::ActionShowTraffic },
        { actionShowConnections, tray::ActionShowConnections },
        { QStringLiteral("Statistics"), tray::ActionShowTraffic }, // COMPAT: v3.20.1
        { actionShowTrafficGraph, tray::ActionShowTrafficGraph },
        { actionShowActivity, tray::ActionShowActivity },
        { actionSwitchFilterEnabled, tray::ActionSwitchFilterEnabled },
        { actionSwitchSnoozeAlerts, tray::ActionSwitchSnoozeAlerts },
        { actionShowBlockTrafficMenu, tray::ActionShowBlockTrafficMenu },
        { actionShowFilterModeMenu, tray::ActionShowFilterModeMenu },
        { actionShowTrayMenu, tray::ActionShowTrayMenu }, { actionIgnore, tray::ActionIgnore }
    };

    return name.isEmpty() ? tray::ActionNone : actionTypeNamesMap.value(name, tray::ActionNone);
}

tray::ActionType defaultActionTypeByClick(tray::ClickType clickType)
{
    switch (clickType) {
    case tray::SingleClick:
        return tray::ActionShowProgramsOrAlert;
    case tray::CtrlSingleClick:
        return tray::ActionShowOptions;
    case tray::AltSingleClick:
        return tray::ActionIgnore;
    case tray::DoubleClick:
        return tray::ActionIgnore;
    case tray::MiddleClick:
        return tray::ActionShowTraffic;
    case tray::RightClick:
        return tray::ActionShowTrayMenu;
    default:
        return tray::ActionNone;
    }
}

tray::ClickType clickTypeByMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    switch (button) {
    case Qt::LeftButton: {
        if (modifiers & Qt::ControlModifier) {
            return tray::CtrlSingleClick;
        } else if (modifiers & Qt::AltModifier) {
            return tray::AltSingleClick;
        }
    } break;
    case Qt::MiddleButton: {
        return tray::MiddleClick;
    } break;
    case Qt::RightButton: {
        return tray::RightClick;
    } break;
    }

    return tray::SingleClick;
}

}
