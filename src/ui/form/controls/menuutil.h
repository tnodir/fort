#ifndef MENUUTIL_H
#define MENUUTIL_H

#include <QObject>
#include <QVariant>

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QWidget)

class MenuUtil
{
public:
    struct AddActionArgs
    {
        QString iconPath;
        const QObject *receiver = nullptr;
        const char *member = nullptr;
        QVariant userData;
        bool checkable = false;
        bool checked = false;
    };

    static QMenu *createMenu(QWidget *parent = nullptr);
    static QMenu *createMenuByLayout(QBoxLayout *layout, QWidget *parent);
    static void setMenuLayout(QMenu *menu, QBoxLayout *layout);

    static QAction *addAction(QMenu *menu, const AddActionArgs &a);
    static void setActionCheckable(QAction *action, bool checked = false);

    static QAction *actionByData(const QList<QAction *> &actions, const QVariant &data);
    static QAction *menuActionByData(QMenu *menu, const QVariant &data);

    // A select menu's default action is its selected one, the menu's icon is of it, its tool tip is
    // "<title>: <action's tool tip>"
    static int selectedActionIndex(const QMenu *menu);
    static void selectMenuAction(QMenu *menu, int index);
    static void selectMenuAction(QMenu *menu, QAction *a);
    static void setSelectMenuTexts(QMenu *menu, const QString &title, const QStringList &texts);

    static void setActionTexts(const QList<QAction *> &actions, const QStringList &texts);

    // Above the point, else below it, inside the screen, as a native menu
    static void popupMenu(QMenu *menu, const QPoint &pos);
};

#endif // MENUUTIL_H
