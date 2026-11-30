#ifndef CONNFILTERAREA_H
#define CONNFILTERAREA_H

#include <QWidget>

#include <util/conf/connlistfilter.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class LabelSpinCombo;

class ConnFilterArea : public QWidget
{
    Q_OBJECT

public:
    explicit ConnFilterArea(QWidget *parent = nullptr);

    int connsLimit() const;

    const ConnListFilter &filter() const { return m_filter; }

    void retranslateUi();

signals:
    void connsLimitChanged(); // by the user's edits only
    void filterChanged(); // by the user's edits only

private:
    void setupUi();
    void setupFilterButton();
    void setupConnsLimit();
    void setupCheckBoxes();
    void setupClearFilter();
    void setupFlagMenus();

    QMenu *createFlagMenu(const QStringList &iconPaths);

    void onFilterEdited();
    void clearFilter();

    void updateFilterIcon();

private:
    ConnListFilter m_filter;

    QPushButton *m_btFilter = nullptr;
    LabelSpinCombo *m_lscConnsLimit = nullptr;
    QCheckBox *m_cbAlerted = nullptr;
    QCheckBox *m_cbTerminated = nullptr;
    QToolButton *m_btClearFilter = nullptr;
    QMenu *m_actionMenu = nullptr;
    QMenu *m_directionMenu = nullptr;
};

#endif // CONNFILTERAREA_H
