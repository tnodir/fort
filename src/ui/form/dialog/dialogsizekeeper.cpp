#include "dialogsizekeeper.h"

#include <QEvent>
#include <QScreen>
#include <QWidget>

#include <conf/confmanager.h>
#include <fortglobal.h>
#include <user/iniuser.h>

using namespace Fort;

DialogSizeKeeper::DialogSizeKeeper(
        QWidget *dialog, const QString &iniGroup, Qt::Orientations orientations) :
    QObject(dialog), m_orientations(orientations), m_iniGroup(iniGroup)
{
    dialog->installEventFilter(this);
}

QWidget *DialogSizeKeeper::dialog() const
{
    return static_cast<QWidget *>(parent());
}

void DialogSizeKeeper::expandToSaved()
{
    QSize savedSize = iniUser().dialogSize(m_iniGroup);
    if (savedSize.isEmpty())
        return;

    if (!(m_orientations & Qt::Horizontal)) {
        savedSize.setWidth(0);
    }
    if (!(m_orientations & Qt::Vertical)) {
        savedSize.setHeight(0);
    }

    auto w = dialog();

    if (const auto screen = w->screen()) {
        savedSize = savedSize.boundedTo(screen->availableGeometry().size());
    }

    w->resize(w->size().expandedTo(savedSize));
}

bool DialogSizeKeeper::eventFilter(QObject *watched, QEvent *event)
{
    // A spontaneous one is of the window's minimizing and restoring
    if (!event->spontaneous()) {
        switch (event->type()) {
        case QEvent::Show:
            expandToSaved();
            break;
        case QEvent::Hide:
            saveSize();
            break;
        default:
            break;
        }
    }

    return QObject::eventFilter(watched, event);
}

void DialogSizeKeeper::saveSize()
{
    const auto w = dialog();

    if (w->isMaximized())
        return;

    iniUser().setDialogSize(m_iniGroup, w->size());

    confManager()->saveIniUser();
}
