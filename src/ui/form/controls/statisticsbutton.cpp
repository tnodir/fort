#include "statisticsbutton.h"

#include <QMenu>

#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <util/iconcache.h>

#include "controlutil.h"

using namespace Fort;

StatisticsButton::StatisticsButton(QWidget *parent) : ToolButton(parent)
{
    setupUi();

    connect(this, &QToolButton::clicked, this, &StatisticsButton::showTrafficWindow);
}

void StatisticsButton::showTrafficWindow()
{
    windowManager()->showTrafficWindow();
}

void StatisticsButton::setupUi()
{
    setIcon(IconCache::icon(":/icons/chart_bar.png"));

    ControlUtil::setToolButtonFlat(this);

    setPopupMode(QToolButton::MenuButtonPopup);
    setMenu(windowManager()->trayIcon()->menu()->statisticsMenu());

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &StatisticsButton::retranslateUi);
    retranslateUi();
}

void StatisticsButton::retranslateUi()
{
    setToolTip(tr("Statistics"));
}
