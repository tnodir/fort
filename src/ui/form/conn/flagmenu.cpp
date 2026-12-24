#include "flagmenu.h"

#include <QCoreApplication>

#include <algorithm>

#include <form/controls/menuutil.h>
#include <model/connlistmodel.h>
#include <util/iconcache.h>

namespace {

// The menu's items
inline constexpr Qt::CheckState checkStates[] = {
    Qt::PartiallyChecked,
    Qt::Unchecked,
    Qt::Checked,
};

}

FlagMenu::FlagMenu(const QStringList &iconPaths, QWidget *parent) : QMenu(parent)
{
    setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    for (const auto &iconPath : iconPaths) {
        addAction(IconCache::icon(iconPath), QString());
    }

    setCheckState(Qt::PartiallyChecked);

    connect(this, &QMenu::triggered, this, [&](QAction *a) {
        MenuUtil::selectMenuAction(this, a);

        emit edited();
    });
}

FlagMenu *FlagMenu::createDirectionMenu(QWidget *parent)
{
    auto menu = new FlagMenu({ ConnListModel::columnIconPath(ConnListColumn::Direction),
                                     ConnListModel::directionIconPath(/*inbound=*/false),
                                     ConnListModel::directionIconPath(/*inbound=*/true) },
            parent);
    menu->setObjectName("directionMenu");

    return menu;
}

Qt::CheckState FlagMenu::checkState() const
{
    return checkStates[MenuUtil::selectedActionIndex(this)];
}

void FlagMenu::setCheckState(Qt::CheckState v)
{
    const int index = int(std::ranges::find(checkStates, v) - std::begin(checkStates));

    MenuUtil::selectMenuAction(this, index);
}

void FlagMenu::retranslateDirectionMenu()
{
    // In the ConnFilterArea's context
    MenuUtil::setSelectMenuTexts(this, ConnListModel::columnName(ConnListColumn::Direction),
            { QCoreApplication::translate("ConnFilterArea", "All"),
                    ConnListModel::directionText(/*inbound=*/false),
                    ConnListModel::directionText(/*inbound=*/true) });
}
