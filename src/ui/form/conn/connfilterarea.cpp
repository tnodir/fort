#include "connfilterarea.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

#include <conf/app.h>
#include <form/controls/controlutil.h>
#include <form/controls/labelspincombo.h>
#include <model/connlistmodel.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>

namespace {

inline constexpr auto filterIconPath = ":/icons/table_tab_search.png";

inline constexpr int connsLimitMax = 9999;

inline constexpr std::array connsLimitValues = { 50, 0, 100, 500, 1000, 5000 };

// A flag menu's items: All, the flag's Unchecked and Checked values
inline constexpr Qt::CheckState flagMenuCheckStates[] = {
    Qt::PartiallyChecked,
    Qt::Unchecked,
    Qt::Checked,
};

Qt::CheckState flagMenuCheckState(QMenu *menu)
{
    return flagMenuCheckStates[ControlUtil::selectedActionIndex(menu)];
}

void setFlagMenuCheckState(QMenu *menu, Qt::CheckState v)
{
    const int index =
            int(std::ranges::find(flagMenuCheckStates, v) - std::begin(flagMenuCheckStates));

    ControlUtil::selectMenuAction(menu, index);
}

}

ConnFilterArea::ConnFilterArea(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

int ConnFilterArea::connsLimit() const
{
    return m_lscConnsLimit->spinBox()->value();
}

void ConnFilterArea::setApp(const App &app, const QString &appName)
{
    m_app = app.connApp();

    m_cbApp->setText(appName);
    m_cbApp->setToolTip(app.appPath);
    m_cbApp->setChecked(true);
    m_appSeparator->setVisible(true);
    m_cbApp->setVisible(true);

    updateFilter();
}

void ConnFilterArea::retranslateUi()
{
    const QString allText = tr("All");

    m_btFilter->setToolTip(tr("Filters"));

    m_lscConnsLimit->label()->setText(tr("Last connections:"));
    m_lscConnsLimit->spinBox()->setSpecialValueText(allText);
    m_lscConnsLimit->setNames({ tr("Custom"), allText, "100", "500", "1K", "5K" });

    m_cbAlerted->setText(tr("Alerted"));
    m_cbTerminated->setText(ConnListModel::terminatedText());

    m_btClearFilter->setText(tr("Clear Filters"));

    ControlUtil::setSelectMenuTexts(m_actionMenu, ConnListModel::columnName(ConnListColumn::Action),
            { allText, ConnListModel::actionText(/*blocked=*/false),
                    ConnListModel::actionText(/*blocked=*/true) });
    ControlUtil::setSelectMenuTexts(m_directionMenu,
            ConnListModel::columnName(ConnListColumn::Direction),
            { allText, ConnListModel::directionText(/*inbound=*/false),
                    ConnListModel::directionText(/*inbound=*/true) });
}

void ConnFilterArea::setupUi()
{
    setupFilterButton();
    setupFlagMenus();

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btFilter, ControlUtil::createMenuToolButton(m_actionMenu),
                    ControlUtil::createMenuToolButton(m_directionMenu) },
            /*margin=*/0);

    this->setLayout(layout);

    updateFilterIcon();
}

void ConnFilterArea::setupFilterButton()
{
    setupConnsLimit();
    setupCheckBoxes();
    setupApp();
    setupClearFilter();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_lscConnsLimit, ControlUtil::createHSeparator(), m_cbAlerted, m_cbTerminated,
                    m_appSeparator, m_cbApp, ControlUtil::createHSeparator() });
    layout->addWidget(m_btClearFilter, 0, Qt::AlignCenter);

    auto menu = ControlUtil::createMenuByLayout(layout, this);

    m_btFilter = ControlUtil::createButton(filterIconPath);
    m_btFilter->setObjectName("btFilter");
    m_btFilter->setMenu(menu);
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

void ConnFilterArea::setupApp()
{
    // Hidden till a program is chosen
    m_appSeparator = ControlUtil::createHSeparator();
    m_appSeparator->setVisible(false);

    m_cbApp = ControlUtil::createCheckBox(":/icons/application.png");
    m_cbApp->setObjectName("cbApp");
    m_cbApp->setVisible(false);
    connect(m_cbApp, &QCheckBox::clicked, this, [&] { onFilterEdited(); });
}

void ConnFilterArea::setupClearFilter()
{
    m_btClearFilter =
            ControlUtil::createFlatToolButton(":/icons/broom.png", [&] { clearMenuFilters(); });
    m_btClearFilter->setObjectName("btClearFilter");
}

void ConnFilterArea::setupFlagMenus()
{
    m_actionMenu = createFlagMenu({ ConnListModel::columnIconPath(ConnListColumn::Action),
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK) });
    m_actionMenu->setObjectName("actionMenu");

    m_directionMenu = createFlagMenu({ ConnListModel::columnIconPath(ConnListColumn::Direction),
            ConnListModel::directionIconPath(/*inbound=*/false),
            ConnListModel::directionIconPath(/*inbound=*/true) });
    m_directionMenu->setObjectName("directionMenu");
}

QMenu *ConnFilterArea::createFlagMenu(const QStringList &iconPaths)
{
    auto menu = ControlUtil::createMenu(this);

    for (const auto &iconPath : iconPaths) {
        menu->addAction(IconCache::icon(iconPath), QString());
    }

    setFlagMenuCheckState(menu, Qt::PartiallyChecked);

    connect(menu, &QMenu::triggered, this, [=, this](QAction *a) {
        ControlUtil::selectMenuAction(menu, a);

        onFilterEdited();
    });

    return menu;
}

void ConnFilterArea::onFilterEdited()
{
    if (updateFilter()) {
        emit filterChanged();
    }
}

void ConnFilterArea::clearMenuFilters()
{
    m_cbApp->setChecked(false);

    for (auto cb : menuFlagBoxes()) {
        cb->setCheckState(Qt::PartiallyChecked);
    }

    onFilterEdited();
}

std::array<QCheckBox *, 2> ConnFilterArea::menuFlagBoxes() const
{
    return { m_cbAlerted, m_cbTerminated };
}

bool ConnFilterArea::updateFilter()
{
    ConnListFilter filter;
    filter.setFilterValue(ConnListFilter::FilterBlocked, flagMenuCheckState(m_actionMenu));
    filter.setFilterValue(ConnListFilter::FilterInbound, flagMenuCheckState(m_directionMenu));
    filter.setApp(m_cbApp->isChecked() ? m_app : ConnApp());
    filter.setFilterValue(ConnListFilter::FilterAlerted, m_cbAlerted->checkState());
    filter.setFilterValue(ConnListFilter::FilterTerminated, m_cbTerminated->checkState());

    if (m_filter == filter)
        return false;

    m_filter = filter;

    updateFilterIcon();

    return true;
}

void ConnFilterArea::updateFilterIcon()
{
    const bool isMenuFiltered = m_cbApp->isChecked()
            || std::ranges::any_of(menuFlagBoxes(),
                    [](QCheckBox *cb) { return cb->checkState() != Qt::PartiallyChecked; });

    m_btFilter->setIcon(isMenuFiltered ? GuiUtil::overlayIcon(filterIconPath, ":/icons/tick.png")
                                       : IconCache::icon(filterIconPath));
}
