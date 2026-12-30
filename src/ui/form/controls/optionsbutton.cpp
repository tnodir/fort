#include "optionsbutton.h"

#include <QMenu>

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

}

OptionsButton::OptionsButton(int tabIndex, QWidget *parent) :
    ToolButton(parent), m_tabIndex(tabIndex)
{
    setupUi();

    connect(this, &QToolButton::clicked, this, &OptionsButton::showOptionsWindow);
}

void OptionsButton::showOptionsWindow()
{
    windowManager()->showOptionsWindowTab(m_tabIndex);
}

void OptionsButton::setupUi()
{
    setIcon(IconCache::icon(":/icons/cog.png"));

    ControlUtil::setToolButtonFlat(this);

    setPopupMode(QToolButton::MenuButtonPopup);
    setMenu(trayIcon()->menu()->optionsMenu());

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &OptionsButton::retranslateUi);
    retranslateUi();
}

void OptionsButton::retranslateUi()
{
    setToolTip(tr("Options"));
}
