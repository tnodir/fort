#include "lineedit.h"

#include <QHelpEvent>
#include <QToolTip>

LineEdit::LineEdit(QWidget *parent) : QLineEdit(parent) { }

void LineEdit::setStartText(const QString &v)
{
    setText(v);
    setCursorPosition(0);
}

bool LineEdit::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::ToolTip: {
        // The own tool tip isn't replaced by the text
        if (toolTip().isEmpty()) {
            QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), text(), this);
            return true;
        }
    } break;
    }

    return QLineEdit::event(event);
}
