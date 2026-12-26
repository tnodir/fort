#include "menuutil.h"

#include <QAction>
#include <QBoxLayout>
#include <QGuiApplication>
#include <QMenu>
#include <QScreen>
#include <QWidgetAction>

#include <util/iconcache.h>

#include "focusablemenu.h"
#include "menuwidget.h"
#include "tooltipwidget.h"

namespace {

void updateMenuToolTip(QMenu *menu)
{
    const auto a = menu->defaultAction();
    if (!a)
        return;

    menu->menuAction()->setToolTip(menu->title() + ": " + a->toolTip());
}

// Above the point, else below it, inside the screen, as a native menu: Qt moves a menu down to the
// screen's bottom, over the taskbar, when the point isn't at the cursor
QPoint menuPopupPos(QMenu *menu, const QPoint &pos)
{
    const QScreen *screen = QGuiApplication::screenAt(pos);
    if (!screen)
        return pos;

    const QRect screenRect = screen->geometry();
    const QSize size = menu->sizeHint();

    QRect rect(QPoint(pos.x(), pos.y() - size.height()), size);
    if (rect.top() < screenRect.top()) {
        rect.moveTop(pos.y() + 1);
    }

    return ToolTipWidget::boundedRect(rect, screenRect).topLeft();
}

}

QMenu *MenuUtil::createMenu(QWidget *parent)
{
    auto menu = new QMenu(parent);

    menu->setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    return menu;
}

QMenu *MenuUtil::createMenuByLayout(QBoxLayout *layout, QWidget *parent)
{
    auto menu = new FocusableMenu(parent);

    setMenuLayout(menu, layout);

    return menu;
}

void MenuUtil::setMenuLayout(QMenu *menu, QBoxLayout *layout)
{
    auto wa = new QWidgetAction(menu);

    auto menuWidget = new MenuWidget(menu, wa);
    menuWidget->setLayout(layout);

    wa->setDefaultWidget(menuWidget);
    menu->addAction(wa);
}

QAction *MenuUtil::addAction(QMenu *menu, const AddActionArgs &a)
{
    auto action = new QAction(menu);

    if (a.userData.isValid()) {
        action->setData(a.userData);
    }

    if (!a.iconPath.isEmpty()) {
        action->setIcon(IconCache::icon(a.iconPath));
    }
    if (a.receiver) {
        QObject::connect(action, SIGNAL(triggered(bool)), a.receiver, a.member);
    }
    if (a.checkable) {
        setActionCheckable(action, a.checked);
    }

    menu->addAction(action);

    return action;
}

void MenuUtil::setActionCheckable(QAction *action, bool checked)
{
    action->setCheckable(true);
    action->setChecked(checked);
}

QAction *MenuUtil::actionByData(const QList<QAction *> &actions, const QVariant &data)
{
    for (QAction *a : actions) {
        if (a->data() == data)
            return a;
    }

    return nullptr;
}

QAction *MenuUtil::menuActionByData(QMenu *menu, const QVariant &data)
{
    return actionByData(menu->actions(), data);
}

int MenuUtil::selectedActionIndex(const QMenu *menu)
{
    return menu->actions().indexOf(menu->defaultAction());
}

void MenuUtil::selectMenuAction(QMenu *menu, int index)
{
    selectMenuAction(menu, menu->actions().at(index));
}

void MenuUtil::selectMenuAction(QMenu *menu, QAction *a)
{
    menu->setDefaultAction(a);

    menu->setIcon(a->icon());

    // A tool bar shows it on the menu's button
    updateMenuToolTip(menu);
}

void MenuUtil::setSelectMenuTexts(QMenu *menu, const QString &title, const QStringList &texts)
{
    menu->setTitle(title);

    setActionTexts(menu->actions(), texts);
    updateMenuToolTip(menu);
}

void MenuUtil::setActionTexts(const QList<QAction *> &actions, const QStringList &texts)
{
    int index = 0;
    for (QAction *a : actions) {
        a->setText(texts.value(index));

        ++index;
    }
}

void MenuUtil::popupMenu(QMenu *menu, const QPoint &pos)
{
    menu->popup(menuPopupPos(menu, pos));

    // Activated to get the keyboard and to close on a click outside while the app is inactive
    menu->activateWindow();
}
