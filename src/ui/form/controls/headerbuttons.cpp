#include "headerbuttons.h"

#include <QBoxLayout>
#include <QFrame>
#include <QToolButton>

#include "controlutil.h"
#include "menubutton.h"
#include "optionsbutton.h"
#include "statisticsbutton.h"
#include "windowmenubutton.h"

HeaderButtons::HeaderButtons(int optionsTabIndex, QWidget *parent) : QWidget(parent)
{
    setupUi(optionsTabIndex);
}

void HeaderButtons::setSeparatorVisible(bool visible)
{
    m_separator->setVisible(visible);
}

void HeaderButtons::setButtonsVisible(bool visible)
{
    m_btOptions->setVisible(visible);
    m_btStatistics->setVisible(visible);
    m_btMenu->setVisible(visible);
    m_btWindowMenu->setVisible(visible && m_btWindowMenu->formWindow());
}

void HeaderButtons::setupUi(int optionsTabIndex)
{
    // Separator: shown after the window's own controls
    m_separator = ControlUtil::createVSeparator();
    m_separator->setVisible(false);

    // Options button
    m_btOptions = new OptionsButton(optionsTabIndex);
    m_btOptions->setObjectName("btOptions");

    // Statistics button
    m_btStatistics = new StatisticsButton();
    m_btStatistics->setObjectName("btStatistics");

    // Menu button
    m_btMenu = new MenuButton();
    m_btMenu->setObjectName("btMenu");

    // Window Menu button: shown by a dockable window
    m_btWindowMenu = new WindowMenuButton();
    m_btWindowMenu->setObjectName("btWindowMenu");
    m_btWindowMenu->setVisible(false);

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_separator, m_btOptions, m_btStatistics, m_btMenu, m_btWindowMenu }, /*margin=*/0);

    this->setLayout(layout);
}
