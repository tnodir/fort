#include "clickablemenu.h"

#include <QMouseEvent>

ClickableMenu::ClickableMenu(QWidget *parent) : QMenu(parent)
{
    setAttribute(Qt::WA_WindowPropagation); // to inherit default font
}

void ClickableMenu::mousePressEvent(QMouseEvent *event)
{
    // A click outside comes here too and closes the menu: its release goes elsewhere
    m_pressed = rect().contains(event->position().toPoint());

    QMenu::mousePressEvent(event);
}

void ClickableMenu::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_pressed)
        return;

    m_pressed = false;

    QMenu::mouseReleaseEvent(event);

    if (isVisible()) {
        emit clicked();
    }
}
