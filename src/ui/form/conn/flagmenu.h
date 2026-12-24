#ifndef FLAGMENU_H
#define FLAGMENU_H

#include <QMenu>

// A flag's select menu: All, the flag's unchecked and checked values
class FlagMenu : public QMenu
{
    Q_OBJECT

public:
    // The icons are of the menu's items
    explicit FlagMenu(const QStringList &iconPaths, QWidget *parent = nullptr);

    static FlagMenu *createDirectionMenu(QWidget *parent = nullptr);

    // Partially checked: All
    Qt::CheckState checkState() const;
    void setCheckState(Qt::CheckState v);

    void retranslateDirectionMenu();

signals:
    void edited(); // by the user's edits only
};

#endif // FLAGMENU_H
