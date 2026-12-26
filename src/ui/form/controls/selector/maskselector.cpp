#include "maskselector.h"

#include <QAbstractItemModel>
#include <QCheckBox>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/controls/menuutil.h>
#include <form/controls/pushbutton.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <util/bitutil.h>
#include <util/stringutil.h>

using namespace Fort;

namespace {

const char *const idPropertyName = "maskId";

constexpr quint32 getIdMask(int id)
{
    return quint32(1) << (id - 1);
}

constexpr void setIdMask(quint32 &mask, int id, bool on)
{
    mask = on ? (mask | getIdMask(id)) : (mask & ~getIdMask(id));
}

}

MaskSelector::MaskSelector(QAbstractItemModel *listModel, WindowCode listWindowCode,
        const QString &iconPath, QWidget *parent) :
    QWidget(parent), m_listModel(listModel)
{
    setupUi(listWindowCode, iconPath);
    setupListModel();
}

void MaskSelector::hideListWindowButton()
{
    m_btMenu->setIcon(m_btListWindow->icon());
    m_btListWindow->hide();
}

void MaskSelector::setIsTristate(bool isTristate)
{
    m_isTristate = isTristate;
    m_zeroItemState = isTristate ? Qt::PartiallyChecked : Qt::Unchecked;

    if (m_cbZeroItem) {
        m_cbZeroItem->setTristate(isTristate);
    }
}

void MaskSelector::setMask(quint32 mask)
{
    if (m_mask == mask)
        return;

    m_mask = mask;

    resetMenu();
}

void MaskSelector::setUncheckedMask(quint32 uncheckedMask)
{
    if (m_uncheckedMask == uncheckedMask)
        return;

    m_uncheckedMask = uncheckedMask;

    resetMenu();
}

void MaskSelector::setZeroItemState(Qt::CheckState state)
{
    if (m_zeroItemState == state)
        return;

    m_zeroItemState = state;

    resetMenu();
}

void MaskSelector::setZeroItemEnabled(bool enabled)
{
    if (m_zeroItemEnabled == enabled)
        return;

    m_zeroItemEnabled = enabled;

    if (enabled && !m_cbZeroItem) {
        m_cbZeroItem = new QCheckBox(m_menu);
        m_cbZeroItem->setTristate(isTristate());
        connect(m_cbZeroItem, &QCheckBox::clicked, this, &MaskSelector::onZeroCheckBoxClicked);
        m_menuLayout->insertWidget(0, m_cbZeroItem);
    }

    if (m_cbZeroItem) {
        m_cbZeroItem->setVisible(enabled);
    }

    updateMenuEnabled();
}

void MaskSelector::retranslateUi()
{
    retranslateMaskText();

    if (m_cbZeroItem) {
        m_cbZeroItem->setText(zeroItemText());
    }

    m_btListWindow->setToolTip(titleText());
}

void MaskSelector::retranslateMaskText()
{
    QString countText;

    const int count = BitUtil::bitCount(m_mask)
            + (m_zeroItemEnabled && m_zeroItemState == Qt::Checked ? 1 : 0);
    if (count != 0) {
        countText += QString::number(count);
    }

    const int uncheckedCount = BitUtil::bitCount(m_uncheckedMask)
            + (m_zeroItemEnabled && m_isTristate && m_zeroItemState == Qt::Unchecked ? 1 : 0);
    if (uncheckedCount != 0) {
        countText += '^' + QString::number(uncheckedCount);
    }

    m_btMenu->setText(StringUtil::textWithDetails(titleText(), countText));
}

void MaskSelector::onIdRemoved(int id)
{
    if (((m_mask | m_uncheckedMask) & getIdMask(id)) == 0)
        return;

    setIdMask(m_mask, id, false);
    setIdMask(m_uncheckedMask, id, false);

    emit maskChanged();

    retranslateMaskText();
}

void MaskSelector::refreshMenu()
{
    clearMenu();
    updateMenuEnabled();
}

void MaskSelector::setupUi(WindowCode listWindowCode, const QString &iconPath)
{
    // Menu
    m_btMenu = new PushButton();
    m_btMenu->setObjectName("btMenu");

    m_listLayout = new QVBoxLayout();
    m_listLayout->setContentsMargins(0, 0, 0, 0);

    m_menuLayout = new QVBoxLayout();
    m_menuLayout->addLayout(m_listLayout);

    m_menu = MenuUtil::createMenuByLayout(m_menuLayout, m_btMenu);
    m_btMenu->setMenu(m_menu);

    connect(m_menu, &QMenu::aboutToShow, this, &MaskSelector::updateMenu);

    // List Window
    m_btListWindow = ControlUtil::createIconToolButton(
            iconPath, [listWindowCode] { windowManager()->showWindowByCode(listWindowCode); });
    m_btListWindow->setObjectName("btListWindow");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_btMenu, m_btListWindow }, /*margin=*/0);
    layout->setSpacing(0);

    this->setLayout(layout);
}

void MaskSelector::setupListModel()
{
    refreshMenu();

    connect(m_listModel, &QAbstractItemModel::modelReset, this, &MaskSelector::refreshMenu);
    connect(m_listModel, &QAbstractItemModel::dataChanged, this, &MaskSelector::refreshMenu);
}

void MaskSelector::resetMenu()
{
    clearMenu();
    retranslateMaskText();
}

void MaskSelector::clearMenu()
{
    m_menu->close();

    ControlUtil::clearLayout(m_listLayout);
}

void MaskSelector::createMenu()
{
    const quint32 listedMask = this->listedMask();

    const int count = qMin(m_listModel->rowCount(), m_maxCount);
    for (int row = 0; row < count; ++row) {
        const auto item = itemAt(row);

        if ((listedMask & getIdMask(item.id)) == 0)
            continue;

        auto cb = new QCheckBox(item.text, m_menu);
        cb->setTristate(isTristate());
        cb->setProperty(idPropertyName, item.id);

        connect(cb, &QCheckBox::clicked, this, &MaskSelector::onCheckBoxClicked);

        m_listLayout->addWidget(cb);
    }

    // A hidden menu's layout keeps its cached size when its nested layout changes
    m_menuLayout->invalidate();
}

void MaskSelector::updateMenu()
{
    if (m_cbZeroItem) {
        m_cbZeroItem->setCheckState(m_zeroItemState);
    }

    if (m_listLayout->isEmpty()) {
        createMenu();
    }

    int i = m_listLayout->count();
    while (--i >= 0) {
        auto item = m_listLayout->itemAt(i);
        auto cb = static_cast<QCheckBox *>(item->widget());

        const int id = cb->property(idPropertyName).toInt();
        const quint32 idMask = getIdMask(id);
        const bool checked = (m_mask & idMask) != 0;
        const bool unchecked = (m_uncheckedMask & idMask) != 0;

        cb->setCheckState(checked
                        ? Qt::Checked
                        : (!unchecked && isTristate() ? Qt::PartiallyChecked : Qt::Unchecked));
    }
}

void MaskSelector::updateMenuEnabled()
{
    const bool isItemExist =
            m_zeroItemEnabled || (m_listModel->rowCount() != 0 && listedMask() != 0);

    m_btMenu->setEnabled(isItemExist);
}

void MaskSelector::onCheckBoxClicked()
{
    auto cb = qobject_cast<QCheckBox *>(sender());
    const int id = cb->property(idPropertyName).toInt();
    const Qt::CheckState state = cb->checkState();

    setIdMask(m_mask, id, state == Qt::Checked);
    setIdMask(m_uncheckedMask, id, isTristate() && state == Qt::Unchecked);

    emit maskChanged();

    retranslateMaskText();
}

void MaskSelector::onZeroCheckBoxClicked()
{
    m_zeroItemState = m_cbZeroItem->checkState();

    emit maskChanged();

    retranslateMaskText();
}
