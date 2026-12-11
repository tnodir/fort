#ifndef CONNFILTERAREA_H
#define CONNFILTERAREA_H

#include <QWidget>

#include <array>

#include <util/conf/connlistfilter.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class App;
class LabelSpinCombo;

class ConnFilterArea : public QWidget
{
    Q_OBJECT

public:
    explicit ConnFilterArea(QWidget *parent = nullptr);

    int connsLimit() const;

    const ConnListFilter &filter() const { return m_filter; }

    /* Shows the program's item checked */
    void setApp(const App &app, const QString &appName);

    void retranslateUi();

signals:
    void connsLimitChanged(); // by the user's edits only
    void filterChanged(); // by the user's edits only

private:
    void setupUi();
    void setupFilterButton();
    void setupConnsLimit();
    void setupCheckBoxes();
    void setupApp();
    void setupClearFilter();
    void setupFlagMenus();

    QMenu *createFlagMenu(const QStringList &iconPaths);

    void onFilterEdited();
    void clearMenuFilters(); // of the Filters button's menu only

    // The Filters button's menu's check boxes of the flags
    std::array<QCheckBox *, 2> menuFlagBoxes() const;

    /* Returns whether the filter is changed */
    bool updateFilter();

    void updateFilterIcon();

private:
    ConnListFilter m_filter;
    ConnApp m_app; // of the program's item

    QPushButton *m_btFilter = nullptr;
    LabelSpinCombo *m_lscConnsLimit = nullptr;
    QCheckBox *m_cbAlerted = nullptr;
    QCheckBox *m_cbTerminated = nullptr;
    QFrame *m_appSeparator = nullptr;
    QCheckBox *m_cbApp = nullptr;
    QToolButton *m_btClearFilter = nullptr;
    QMenu *m_actionMenu = nullptr;
    QMenu *m_directionMenu = nullptr;
};

#endif // CONNFILTERAREA_H
