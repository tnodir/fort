#include "allowprocessbutton.h"

#include <util/iconcache.h>

AllowProcessButton::AllowProcessButton(QWidget *parent) : AllowTimeButton(/*minSeconds=*/0, parent)
{
    this->setIcon(IconCache::icon(":/icons/tick.png"));
}

void AllowProcessButton::retranslateUi()
{
    AllowTimeButton::retranslateUi(
            tr("Allow Process"), tr("Allow the process till its exit or for the time by the menu"));
}
