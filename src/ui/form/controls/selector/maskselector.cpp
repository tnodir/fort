#include "maskselector.h"

#include <QAbstractItemModel>
#include <QCheckBox>
#include <QFrame>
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

constexpr quint64 getIdMask(int id)
{
    return quint64(1) << id;
}

constexpr void setIdMask(quint64 &mask, int id, bool on)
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

void MaskSelector::setupIconButton()
{
    m_isIconButton = true;

    m_btMenu->setIcon(m_btListWindow->icon());
    m_btListWindow->hide();
}

void MaskSelector::setMask(quint32 mask)
{
    const quint64 idMask = quint64(mask) << 1;
    if (m_idMask == idMask)
        return;

    m_idMask = idMask;

    resetMenu();
}

void MaskSelector::setUncheckedMask(quint32 uncheckedMask)
{
    const quint64 uncheckedIdMask = quint64(uncheckedMask) << 1;
    if (m_uncheckedIdMask == uncheckedIdMask)
        return;

    m_uncheckedIdMask = uncheckedIdMask;

    resetMenu();
}

void MaskSelector::enableZeroItem()
{
    m_hasZeroItem = true;

    refreshMenu();
}

void MaskSelector::addClearButton()
{
    m_btClear = ControlUtil::createFlatToolButton(":/icons/broom.png", [&] { onClearClicked(); });
    m_btClear->setObjectName("btClear");

    m_menuLayout->addWidget(ControlUtil::createHSeparator());
    m_menuLayout->addWidget(m_btClear, 0, Qt::AlignCenter);
}

void MaskSelector::retranslateUi()
{
    retranslateMaskText();
    refreshMenu(); // the items' texts

    if (m_btClear) {
        m_btClear->setText(tr("Clear"));
    }

    m_btListWindow->setToolTip(titleText());
}

void MaskSelector::retranslateMaskText()
{
    QString countText;

    const int count = BitUtil::bitCount(m_idMask);
    if (count != 0) {
        countText += QString::number(count);
    }

    const int uncheckedCount = BitUtil::bitCount(m_uncheckedIdMask);
    if (uncheckedCount != 0) {
        countText += '^' + QString::number(uncheckedCount);
    }

    m_btMenu->setText(
            m_isIconButton ? countText : StringUtil::textWithDetails(titleText(), countText));
}

void MaskSelector::onIdRemoved(int id)
{
    if (((m_idMask | m_uncheckedIdMask) & getIdMask(id)) == 0)
        return;

    setIdMask(m_idMask, id, false);
    setIdMask(m_uncheckedIdMask, id, false);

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

    m_menuLayout = new QVBoxLayout();

    m_listLayout = ControlUtil::createVLayout();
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
    if (m_hasZeroItem) {
        addMenuItem({ .id = 0, .text = zeroItemText() });
    }

    const quint64 listedIdMask = quint64(listedMask()) << 1;

    const int count = qMin(m_listModel->rowCount(), m_maxCount);
    for (int row = 0; row < count; ++row) {
        const auto item = itemAt(row);

        if ((listedIdMask & getIdMask(item.id)) != 0) {
            addMenuItem(item);
        }
    }

    // The list's layout doesn't reset the cached size of its parent one
    m_menuLayout->invalidate();
}

void MaskSelector::addMenuItem(const MaskSelectorItem &item)
{
    auto cb = new QCheckBox(item.text, m_menu);
    cb->setTristate(isTristate());
    cb->setProperty(idPropertyName, item.id);

    connect(cb, &QCheckBox::clicked, this, &MaskSelector::onCheckBoxClicked);

    m_listLayout->addWidget(cb);
}

void MaskSelector::updateMenu()
{
    if (m_listLayout->isEmpty()) {
        createMenu();
    }

    int i = m_listLayout->count();
    while (--i >= 0) {
        auto item = m_listLayout->itemAt(i);
        auto cb = static_cast<QCheckBox *>(item->widget());

        const int id = cb->property(idPropertyName).toInt();
        const quint64 idMask = getIdMask(id);
        const bool checked = (m_idMask & idMask) != 0;
        const bool unchecked = (m_uncheckedIdMask & idMask) != 0;

        cb->setCheckState(checked
                        ? Qt::Checked
                        : (!unchecked && isTristate() ? Qt::PartiallyChecked : Qt::Unchecked));
    }
}

void MaskSelector::updateMenuEnabled()
{
    const bool isItemExist = m_hasZeroItem || (m_listModel->rowCount() != 0 && listedMask() != 0);

    m_btMenu->setEnabled(isItemExist);
}

void MaskSelector::onCheckBoxClicked()
{
    auto cb = qobject_cast<QCheckBox *>(sender());
    const int id = cb->property(idPropertyName).toInt();
    const Qt::CheckState state = cb->checkState();

    setIdMask(m_idMask, id, state == Qt::Checked);
    setIdMask(m_uncheckedIdMask, id, isTristate() && state == Qt::Unchecked);

    emit maskChanged();

    retranslateMaskText();
}

void MaskSelector::onClearClicked()
{
    m_idMask = 0;
    m_uncheckedIdMask = 0;

    updateMenu();

    emit maskChanged();

    retranslateMaskText();
}
