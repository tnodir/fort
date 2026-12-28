#ifndef CONNFILTERAREA_H
#define CONNFILTERAREA_H

#include <array>

#include <util/conf/connlistfilter.h>

#include "connbasefilterarea.h"

QT_FORWARD_DECLARE_CLASS(QLabel)

class GroupsSelector;
class SpinCombo;

class ConnFilterArea : public ConnBaseFilterArea
{
    Q_OBJECT

public:
    explicit ConnFilterArea(QWidget *parent = nullptr);

    int connsLimit() const;

    const ConnListFilter &filter() const { return m_filter; }

    void hideGroupFilter();

    void retranslateUi() override;

signals:
    void connsLimitChanged(); // by the user's edits only

protected:
    bool updateFilter() override;

    bool isMenuFiltered() const override;
    void resetMenuFilters() override;

private:
    void setupUi();
    void setupConnsLimit();
    void setupCheckBoxes();
    void setupGroupsMenu();
    void setupActionMenu();

    // The Filters button's menu's check boxes of the flags
    std::array<QCheckBox *, 2> menuFlagBoxes() const;

private:
    ConnListFilter m_filter;

    QLabel *m_labelConnsLimit = nullptr;
    SpinCombo *m_scConnsLimit = nullptr;
    QCheckBox *m_cbAlerted = nullptr;
    QCheckBox *m_cbTerminated = nullptr;
    QFrame *m_groupsSeparator = nullptr;
    GroupsSelector *m_btGroups = nullptr;
    FlagMenu *m_actionMenu = nullptr;
};

#endif // CONNFILTERAREA_H
