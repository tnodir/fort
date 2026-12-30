#include "menubutton.h"

#include <QGuiApplication>
#include <QMenu>
#include <QMouseEvent>

#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <util/iconcache.h>

#include "controlutil.h"

using namespace Fort;

namespace {

TrayIcon *trayIcon()
{
    return windowManager()->trayIcon();
}

// Such a click shows the menu, the other ones are the tray icon's events
bool isMenuClick(const QMouseEvent *e)
{
    const bool isLeftRightButton =
            (e->button() == Qt::LeftButton || e->button() == Qt::RightButton);

    return isLeftRightButton && e->modifiers() == Qt::NoModifier;
}

}

MenuButton::MenuButton(QWidget *parent) : ToolButton(parent)
{
    setupUi();
}

void MenuButton::setupUi()
{
    setIcon(IconCache::icon(":/icons/large_tiles.png"));

    ControlUtil::setToolButtonFlat(this);

    setPopupMode(QToolButton::InstantPopup);
    setMenu(trayIcon()->menu());

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &MenuButton::retranslateUi);
    retranslateUi();
}

void MenuButton::retranslateUi()
{
    setToolTip(tr("Menu"));
}

void MenuButton::mousePressEvent(QMouseEvent *e)
{
    m_trayPressed = !isMenuClick(e);

    if (!m_trayPressed) {
        ToolButton::mousePressEvent(e);
    }
}

void MenuButton::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_trayPressed) {
        ToolButton::mouseReleaseEvent(e);
        return;
    }

    m_trayPressed = false;

    trayIcon()->processMouseClick(e->button(), e->modifiers());
}
