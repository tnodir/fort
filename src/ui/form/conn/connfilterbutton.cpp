#include "connfilterbutton.h"

#include <QCheckBox>
#include <QFrame>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <model/connlistmodel.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>

namespace {

inline constexpr auto filterIconPath = ":/icons/table_tab_search.png";

}

ConnFilterButton::ConnFilterButton(QWidget *parent) : PushButton(parent)
{
    setupUi();
}

void ConnFilterButton::retranslateUi()
{
    this->setToolTip(tr("Filters"));

    m_cbBlocked->setText(ConnListModel::actionText(/*blocked=*/true));
    m_cbInbound->setText(ConnListModel::directionText(/*inbound=*/true));
    m_cbAlerted->setText(tr("Alerted"));
    m_cbTerminated->setText(ConnListModel::terminatedText());

    m_btClearFilter->setText(tr("Clear Filters"));
}

void ConnFilterButton::setupUi()
{
    setupCheckBoxes();
    setupClearFilter();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_cbBlocked, m_cbInbound, m_cbAlerted, m_cbTerminated });
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_btClearFilter, 0, Qt::AlignCenter);

    auto menu = ControlUtil::createMenuByLayout(layout, this);

    this->setMenu(menu);

    updateIcon();
}

void ConnFilterButton::setupCheckBoxes()
{
    const auto onClicked = [&] { onFilterEdited(); };

    m_cbBlocked = ControlUtil::createCheckStateBox(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK), Qt::PartiallyChecked,
            onClicked);
    m_cbBlocked->setObjectName("cbBlocked");

    m_cbInbound = ControlUtil::createCheckStateBox(
            ConnListModel::directionIconPath(/*inbound=*/true), Qt::PartiallyChecked, onClicked);
    m_cbInbound->setObjectName("cbInbound");

    m_cbAlerted =
            ControlUtil::createCheckStateBox(":/icons/error.png", Qt::PartiallyChecked, onClicked);
    m_cbAlerted->setObjectName("cbAlerted");

    m_cbTerminated =
            ControlUtil::createCheckStateBox(":/icons/script.png", Qt::PartiallyChecked, onClicked);
    m_cbTerminated->setObjectName("cbTerminated");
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
    filter.setFilterValue(ConnListFilter::FilterBlocked, m_cbBlocked->checkState());
    filter.setFilterValue(ConnListFilter::FilterInbound, m_cbInbound->checkState());
    filter.setFilterValue(ConnListFilter::FilterAlerted, m_cbAlerted->checkState());
    filter.setFilterValue(ConnListFilter::FilterTerminated, m_cbTerminated->checkState());

    if (m_filter == filter)
        return;

    m_filter = filter;

    updateIcon();

    emit filterChanged();
}

void ConnFilterButton::clearFilter()
{
    m_cbBlocked->setCheckState(Qt::PartiallyChecked);
    m_cbInbound->setCheckState(Qt::PartiallyChecked);
    m_cbAlerted->setCheckState(Qt::PartiallyChecked);
    m_cbTerminated->setCheckState(Qt::PartiallyChecked);

    onFilterEdited();
}

void ConnFilterButton::updateIcon()
{
    this->setIcon(m_filter.isEmpty() ? IconCache::icon(filterIconPath)
                                     : GuiUtil::overlayIcon(filterIconPath, ":/icons/tick.png"));
}
