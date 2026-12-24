#ifndef CONNBASEFILTERAREA_H
#define CONNBASEFILTERAREA_H

#include <QWidget>

#include <util/conf/connapp.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class App;
class FlagMenu;

// The base of the connections' filter areas: the Filters button's menu with the program's item,
// the Direction menu
class ConnBaseFilterArea : public QWidget
{
    Q_OBJECT

public:
    /* Shows the program's item checked */
    void setApp(const App &app, const QString &appName);

    virtual void retranslateUi();

signals:
    void filterChanged();

protected:
    explicit ConnBaseFilterArea(QWidget *parent = nullptr);

    QPushButton *filterButton() const { return m_btFilter; }
    QCheckBox *appBox() const { return m_cbApp; }
    FlagMenu *directionMenu() const { return m_directionMenu; }

    // Null: any program
    ConnApp checkedApp() const;

    // The flags are above the program's item, the other rows' items are below it
    void setupFilterButton(
            const QList<QWidget *> &flagWidgets, const QList<QWidget *> &rowWidgets = {});
    void setupDirectionMenu();

    // Hidden till a row is chosen
    QCheckBox *createRowBox(const QString &iconPath, const QString &objectName);
    void checkRowBox(QCheckBox *cb, const QString &text);

    void onFilterEdited();

    /* Returns whether the filter is changed */
    virtual bool updateFilter() = 0;

    // Of the Filters button's menu only
    virtual bool isMenuFiltered() const;
    virtual void resetMenuFilters();

    void updateFilterIcon();

private:
    void setupClearFilter();

private:
    ConnApp m_app; // of the program's item

    QPushButton *m_btFilter = nullptr;
    QFrame *m_rowSeparator = nullptr;
    QCheckBox *m_cbApp = nullptr;
    QToolButton *m_btClearFilter = nullptr;
    FlagMenu *m_directionMenu = nullptr;
};

#endif // CONNBASEFILTERAREA_H
