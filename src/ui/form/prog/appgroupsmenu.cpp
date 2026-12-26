#include "appgroupsmenu.h"

#include <QCheckBox>
#include <QVBoxLayout>

#include <conf/confappmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/menuutil.h>
#include <form/controls/selector/groupsselector.h>
#include <fortglobal.h>
#include <model/grouplistmodel.h>
#include <util/conf/confutil.h>
#include <util/iconcache.h>

using namespace Fort;

AppGroupsMenu::AppGroupsMenu(QWidget *parent) : FocusableMenu(parent)
{
    setupUi();
}

void AppGroupsMenu::setAppIdList(const QVector<qint64> &appIdList)
{
    m_appIdList = appIdList;

    updateGroupMasks();

    ControlUtil::clearLayout(m_groupsLayout);

    const auto groupListModel = Fort::groupListModel();

    const int count = qMin(groupListModel->rowCount(), ConfUtil::groupMaxCount());
    for (int row = 0; row < count; ++row) {
        m_groupsLayout->addWidget(createGroupCheckBox(groupListModel->groupRowAt(row)));
    }
}

void AppGroupsMenu::setupUi()
{
    setIcon(IconCache::icon(":/icons/application_double.png"));

    m_groupsLayout = new QVBoxLayout();

    MenuUtil::setMenuLayout(this, m_groupsLayout);
}

void AppGroupsMenu::updateGroupMasks()
{
    m_allGroups = m_appIdList.isEmpty() ? 0 : quint32(-1);
    m_anyGroups = 0;

    for (const qint64 appId : std::as_const(m_appIdList)) {
        const quint32 groups = confAppManager()->appById(appId).groups;

        m_allGroups &= groups;
        m_anyGroups |= groups;
    }
}

Qt::CheckState AppGroupsMenu::groupCheckState(quint8 groupId) const
{
    const quint32 groupBit = (quint32(1) << (groupId - 1));

    if ((m_allGroups & groupBit) != 0)
        return Qt::Checked;

    return (m_anyGroups & groupBit) != 0 ? Qt::PartiallyChecked : Qt::Unchecked;
}

QCheckBox *AppGroupsMenu::createGroupCheckBox(const GroupRow &groupRow)
{
    const quint8 groupId = groupRow.groupId;

    const QString text = GroupsSelector::groupText(groupRow, GroupListModel::menuLabel(groupRow));

    auto cb = new QCheckBox(text, this);
    cb->setCheckState(groupCheckState(groupId)); // tristate when partially checked

    connect(cb, &QCheckBox::clicked, this, [this, cb, groupId](bool checked) {
        // The programs aren't mixed anymore
        cb->setTristate(false);

        emit groupSwitched(m_appIdList, groupId, checked);
    });

    return cb;
}
