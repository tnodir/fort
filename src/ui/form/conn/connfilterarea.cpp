#include "connfilterarea.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>

#include <algorithm>
#include <array>

#include <form/controls/controlutil.h>
#include <form/controls/labelspincombo.h>
#include <form/controls/menuutil.h>
#include <form/controls/pushbutton.h>
#include <form/controls/selector/groupsselector.h>
#include <model/connlistmodel.h>
#include <util/net/actionrange.h>

#include "flagmenu.h"

namespace {

inline constexpr int connsLimitMax = 9999;

inline constexpr std::array connsLimitValues = { 50, 0, 100, 500, 1000, 5000 };

}

ConnFilterArea::ConnFilterArea(QWidget *parent) : ConnBaseFilterArea(parent)
{
    setupUi();
}

int ConnFilterArea::connsLimit() const
{
    return m_lscConnsLimit->spinBox()->value();
}

void ConnFilterArea::hideGroupFilter()
{
    m_btGroups->hide();
}

void ConnFilterArea::retranslateUi()
{
    ConnBaseFilterArea::retranslateUi();

    const QString allText = tr("All");

    m_lscConnsLimit->label()->setText(tr("Last connections:"));
    m_lscConnsLimit->spinBox()->setSpecialValueText(allText);
    m_lscConnsLimit->setNames({ tr("Custom"), allText, "100", "500", "1K", "5K" });

    m_cbAlerted->setText(tr("Alerted"));
    m_cbTerminated->setText(ConnListModel::terminatedText());

    MenuUtil::setSelectMenuTexts(m_actionMenu, ConnListModel::columnName(ConnListColumn::Action),
            { allText, ConnListModel::actionText(/*blocked=*/false),
                    ConnListModel::actionText(/*blocked=*/true) });

    m_btGroups->retranslateUi();
    m_btGroups->menuButton()->setToolTip(
            QCoreApplication::translate("ProgramsWindow", "Filter by Groups"));
}

void ConnFilterArea::setupUi()
{
    setupConnsLimit();
    setupCheckBoxes();

    setupFilterButton(
            { m_lscConnsLimit, ControlUtil::createHSeparator(), m_cbAlerted, m_cbTerminated });

    setupActionMenu();
    setupDirectionMenu();
    setupGroupsMenu();

    auto layout = ControlUtil::createHLayoutByWidgets(
            { filterButton(), ControlUtil::createMenuToolButton(m_actionMenu),
                    ControlUtil::createMenuToolButton(directionMenu()), m_btGroups },
            /*margin=*/0);

    this->setLayout(layout);

    updateFilterIcon();
}

void ConnFilterArea::setupConnsLimit()
{
    const auto connsLimitList = SpinCombo::makeValuesList(connsLimitValues);
    m_lscConnsLimit = ControlUtil::createSpinCombo({ /*all*/ 0, 0, connsLimitMax }, connsLimitList,
            {}, [&](int /*value*/) { emit connsLimitChanged(); });
    m_lscConnsLimit->setObjectName("lscConnsLimit");
    m_lscConnsLimit->spinBox()->setFixedWidth(60);
    m_lscConnsLimit->comboBox()->setFixedWidth(60);
}

void ConnFilterArea::setupCheckBoxes()
{
    const auto onClicked = [&] { onFilterEdited(); };

    m_cbAlerted =
            ControlUtil::createCheckStateBox(":/icons/error.png", Qt::PartiallyChecked, onClicked);
    m_cbAlerted->setObjectName("cbAlerted");

    m_cbTerminated =
            ControlUtil::createCheckStateBox(":/icons/script.png", Qt::PartiallyChecked, onClicked);
    m_cbTerminated->setObjectName("cbTerminated");
}

void ConnFilterArea::setupActionMenu()
{
    m_actionMenu =
            new FlagMenu({ ConnListModel::columnIconPath(ConnListColumn::Action),
                                 ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
                                 ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK) },
                    this);
    m_actionMenu->setObjectName("actionMenu");

    connect(m_actionMenu, &FlagMenu::edited, this, &ConnFilterArea::onFilterEdited);
}

void ConnFilterArea::setupGroupsMenu()
{
    m_btGroups = new GroupsSelector();
    m_btGroups->setObjectName("btGroups");
    m_btGroups->menuButton()->setFlat(true);
    m_btGroups->hideListWindowButton();
    m_btGroups->setIsTristate(true);
    m_btGroups->enableNoGroupItem();

    connect(m_btGroups, &GroupsSelector::maskChanged, this, &ConnFilterArea::onFilterEdited);
}

std::array<QCheckBox *, 2> ConnFilterArea::menuFlagBoxes() const
{
    return { m_cbAlerted, m_cbTerminated };
}

bool ConnFilterArea::updateFilter()
{
    ConnListFilter filter;
    filter.setFilterValue(ConnListFilter::FilterBlocked, m_actionMenu->checkState());
    filter.setFilterValue(ConnListFilter::FilterInbound, directionMenu()->checkState());
    filter.setIncludeGroups(m_btGroups->mask());
    filter.setExcludeGroups(m_btGroups->uncheckedMask());
    filter.setNoGroup(m_btGroups->noGroupState());
    filter.setApp(checkedApp());
    filter.setFilterValue(ConnListFilter::FilterAlerted, m_cbAlerted->checkState());
    filter.setFilterValue(ConnListFilter::FilterTerminated, m_cbTerminated->checkState());

    if (m_filter == filter)
        return false;

    m_filter = filter;

    return true;
}

bool ConnFilterArea::isMenuFiltered() const
{
    return ConnBaseFilterArea::isMenuFiltered()
            || std::ranges::any_of(menuFlagBoxes(),
                    [](QCheckBox *cb) { return cb->checkState() != Qt::PartiallyChecked; });
}

void ConnFilterArea::resetMenuFilters()
{
    ConnBaseFilterArea::resetMenuFilters();

    for (auto cb : menuFlagBoxes()) {
        cb->setCheckState(Qt::PartiallyChecked);
    }
}
