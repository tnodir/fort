#include "menuutil.h"

#include <QAction>
#include <QBoxLayout>
#include <QMenu>
#include <QWidgetAction>

#include "focusablemenu.h"
#include "menuwidget.h"

namespace {

void updateMenuToolTip(QMenu *menu)
{
    const auto a = menu->defaultAction();
    if (!a)
        return;

    menu->menuAction()->setToolTip(menu->title() + ": " + a->toolTip());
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
    auto wa = new QWidgetAction(menu);

    auto menuWidget = new MenuWidget(menu, wa);
    menuWidget->setLayout(layout);

    wa->setDefaultWidget(menuWidget);
    menu->addAction(wa);

    return menu;
}

QAction *MenuUtil::menuActionByData(QMenu *menu, const QVariant &data)
{
    const auto actions = menu->actions();

    for (QAction *a : actions) {
        if (a->data() == data)
            return a;
    }

    return nullptr;
}

int MenuUtil::selectedActionIndex(QMenu *menu)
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
