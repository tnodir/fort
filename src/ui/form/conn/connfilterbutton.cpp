#include "connfilterbutton.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QMenu>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <array>
#include <utility>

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

}

ConnFilterButton::ConnFilterButton(QWidget *parent) : PushButton(parent)
{
    setupUi();
}

int ConnFilterButton::connsLimit() const
{
    return m_lscConnsLimit->spinBox()->value();
}

void ConnFilterButton::retranslateUi()
{
    this->setToolTip(tr("Filters"));

    m_lscConnsLimit->label()->setText(tr("Last connections:"));
    const QString allText = tr("All");
    m_lscConnsLimit->spinBox()->setSpecialValueText(allText);
    m_lscConnsLimit->setNames({ tr("Custom"), allText, "100", "500", "1K", "5K" });

    const QStringList filterTexts = { ConnListModel::actionText(/*blocked=*/true),
        ConnListModel::directionText(/*inbound=*/true), tr("Alerted"),
        ConnListModel::terminatedText() };
    for (int i = 0; i < m_cbFilters.size(); ++i) {
        m_cbFilters[i]->setText(filterTexts[i]);
    }

    m_btClearFilter->setText(tr("Clear Filters"));
}

void ConnFilterButton::setupUi()
{
    setupConnsLimit();
    setupCheckBoxes();
    setupClearFilter();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_lscConnsLimit, ControlUtil::createHSeparator() });
    for (auto cb : std::as_const(m_cbFilters)) {
        layout->addWidget(cb);
    }
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_btClearFilter, 0, Qt::AlignCenter);

    auto menu = ControlUtil::createMenuByLayout(layout, this);

    this->setMenu(menu);

    updateIcon();
}

void ConnFilterButton::setupConnsLimit()
{
    const auto connsLimitList = SpinCombo::makeValuesList(connsLimitValues);
    m_lscConnsLimit = ControlUtil::createSpinCombo({ /*all*/ 0, 0, connsLimitMax }, connsLimitList,
            {}, [&](int /*value*/) { emit connsLimitChanged(); });
    m_lscConnsLimit->setObjectName("lscConnsLimit");
    m_lscConnsLimit->spinBox()->setFixedWidth(60);
    m_lscConnsLimit->comboBox()->setFixedWidth(60);
}

void ConnFilterButton::setupCheckBoxes()
{
    // In the order of the filter flags' bits
    const struct
    {
        QString iconPath;
        const char *objectName;
    } filterBoxes[] = {
        { ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK), "cbBlocked" },
        { ConnListModel::directionIconPath(/*inbound=*/true), "cbInbound" },
        { ":/icons/error.png", "cbAlerted" },
        { ":/icons/script.png", "cbTerminated" },
    };

    const auto onClicked = [&] { onFilterEdited(); };

    for (const auto &box : filterBoxes) {
        auto cb = ControlUtil::createCheckStateBox(box.iconPath, Qt::PartiallyChecked, onClicked);
        cb->setObjectName(box.objectName);

        m_cbFilters.append(cb);
    }
}

void ConnFilterButton::setupClearFilter()
{
    m_btClearFilter =
            ControlUtil::createFlatToolButton(":/icons/broom.png", [&] { clearFilter(); });
    m_btClearFilter->setObjectName("btClearFilter");
}

void ConnFilterButton::onFilterEdited()
{
    ConnListFilter filter;
    for (int i = 0; i < m_cbFilters.size(); ++i) {
        const auto flag = ConnListFilter::FilterFlag(1 << i);
        filter.setFilterValue(flag, m_cbFilters[i]->checkState());
    }

    if (m_filter == filter)
        return;

    m_filter = filter;

    updateIcon();

    emit filterChanged();
}

void ConnFilterButton::clearFilter()
{
    for (auto cb : std::as_const(m_cbFilters)) {
        cb->setCheckState(Qt::PartiallyChecked);
    }

    onFilterEdited();
}

void ConnFilterButton::updateIcon()
{
    this->setIcon(m_filter.isEmpty() ? IconCache::icon(filterIconPath)
                                     : GuiUtil::overlayIcon(filterIconPath, ":/icons/tick.png"));
}
