#include "actioncheckbox.h"

#include <QAction>

#include "controlutil.h"

ActionCheckBox::ActionCheckBox(QAction *action, QWidget *parent) :
    QCheckBox(parent), m_action(action)
{
    updateState();

    connect(m_action, &QAction::changed, this, &ActionCheckBox::updateState);
    connect(this, &QCheckBox::clicked, m_action, &QAction::trigger);
}

void ActionCheckBox::updateState()
{
    setText(ControlUtil::escapeMnemonic(m_action->iconText()));
    setToolTip(m_action->toolTip());
    setEnabled(m_action->isEnabled());
    setChecked(m_action->isChecked());
}
