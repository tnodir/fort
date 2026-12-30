#include "progheaderbuttons.h"

#include <QAction>
#include <QBoxLayout>
#include <QFrame>
#include <QToolButton>

#include <form/controls/controlutil.h>
#include <form/controls/menubutton.h>

ProgHeaderButtons::ProgHeaderButtons(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void ProgHeaderButtons::setConnsActions(QAction *pendingConns, QAction *conns)
{
    m_btPendingConns->setDefaultAction(pendingConns);
    m_btConnections->setDefaultAction(conns);
}

void ProgHeaderButtons::setPendingConnsVisible(bool visible)
{
    m_btPendingConns->setVisible(visible);
}

void ProgHeaderButtons::addPageButton(QToolButton *bt)
{
    m_layout->insertWidget(0, bt);
}

void ProgHeaderButtons::setupUi()
{
    // Paused Connections button: with their count
    m_btPendingConns = ControlUtil::createFlatToolButton(QString());
    m_btPendingConns->setObjectName("btPendingConns");

    // Connections button
    m_btConnections = ControlUtil::createIconToolButton(QString());
    m_btConnections->setObjectName("btConnections");

    // Menu button
    m_btMenu = new MenuButton();
    m_btMenu->setObjectName("btMenu");

    m_layout = ControlUtil::createHLayoutByWidgets(
            { m_btPendingConns, m_btConnections, ControlUtil::createVSeparator(), m_btMenu },
            /*margin=*/0);

    this->setLayout(m_layout);
}
