#ifndef MENUUTIL_H
#define MENUUTIL_H

#include <QObject>

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QVariant)
QT_FORWARD_DECLARE_CLASS(QWidget)

class MenuUtil
{
public:
    static QMenu *createMenu(QWidget *parent = nullptr);
    static QMenu *createMenuByLayout(QBoxLayout *layout, QWidget *parent);

    static QAction *menuActionByData(QMenu *menu, const QVariant &data);

    // A select menu's default action is its selected one, the menu's icon is of it, its tool tip is
    // "<title>: <action's tool tip>"
    static int selectedActionIndex(QMenu *menu);
    static void selectMenuAction(QMenu *menu, int index);
    static void selectMenuAction(QMenu *menu, QAction *a);
    static void setSelectMenuTexts(QMenu *menu, const QString &title, const QStringList &texts);

    static void setActionTexts(const QList<QAction *> &actions, const QStringList &texts);
};

#endif // MENUUTIL_H
