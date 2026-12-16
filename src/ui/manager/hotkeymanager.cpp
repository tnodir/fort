#include "hotkeymanager.h"

#include <QAction>
#include <QKeySequence>

#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/osutil.h>

#include "nativeeventfilter.h"

using namespace Fort;

namespace {

QKeyCombination getActionKey(QAction *action)
{
    const QKeySequence keySequence = action->shortcut();

    return keySequence.isEmpty() ? QKeyCombination() : keySequence[0];
}

}

HotKeyManager::HotKeyManager(QObject *parent) : QObject(parent) { }

void HotKeyManager::initialize(const IniUser &iniUser)
{
    updateShortcuts(iniUser);

    const bool global = iniUser.hotKeyGlobal();

    if (m_global == global && !checkShortcutsChanged())
        return;

    m_global = global;

    updateActions();
}

void HotKeyManager::setUp()
{
    connect(nativeEventFilter(), &NativeEventFilter::hotKeyPressed, this,
            &HotKeyManager::onHotKeyPressed);
}

void HotKeyManager::tearDown()
{
    nativeEventFilter()->disconnect(this);

    removeActions();
}

void HotKeyManager::addAction(QAction *action, const char *iniKey)
{
    m_hotKeyActions.append({ getActionKey(action), iniKey, action });
}

void HotKeyManager::removeActions()
{
    nativeEventFilter()->unregisterHotKeys();

    m_hotKeyActions.clear();
}

void HotKeyManager::updateShortcuts(const IniUser &iniUser)
{
    // An action's shortcut works in the app's windows without the registered hot key
    const bool enabled = iniUser.hotKeyEnabled();

    int groupIndex = 0;
    int ruleIndex = 0;
    for (const HotKeyAction &h : std::as_const(m_hotKeyActions)) {
        const QString shortcutText = enabled ? iniUser.hotKeyValue(h.iniKey) : QString();
        QKeySequence shortcut = QKeySequence::fromString(shortcutText);

        if (!shortcut.isEmpty() && h.iniKey == HotKey::appGroupModifier) {
            const QKeyCombination key = shortcut[0];

            shortcut = key.keyboardModifiers() | (Qt::Key_F1 + groupIndex);
            ++groupIndex;
        }

        if (!shortcut.isEmpty() && h.iniKey == HotKey::ruleModifier) {
            const QKeyCombination key = shortcut[0];

            shortcut = key.keyboardModifiers() | (Qt::Key_F1 + ruleIndex);
            ++ruleIndex;
        }

        h.action->setShortcut(shortcut);
    }
}

void HotKeyManager::updateActions()
{
    auto nativeEventFilter = Fort::nativeEventFilter();

    nativeEventFilter->unregisterHotKeys();

    int hotKeyId = 0;
    for (HotKeyAction &h : m_hotKeyActions) {
        h.key = getActionKey(h.action);

        if (global()) {
            nativeEventFilter->registerHotKey(hotKeyId, h.key);
        }

        ++hotKeyId;
    }
}

bool HotKeyManager::checkShortcutsChanged() const
{
    for (const HotKeyAction &h : m_hotKeyActions) {
        if (h.key != getActionKey(h.action))
            return true;
    }

    return false;
}

void HotKeyManager::onHotKeyPressed(int hotKeyId)
{
    if (WindowManager::activateModalWidget())
        return;

    QAction *action = m_hotKeyActions.value(hotKeyId).action;
    if (action && action->isEnabled()) {
        action->trigger();
        OsUtil::beep();
    }
}
