#include "appoptionmenu.h"

#include <QActionGroup>

#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

inline constexpr int mixedOptionId = -1;

}

AppOptionMenu::AppOptionMenu(
        const QString &iconPath, quint8 App::*option, const FillFunc &fillFunc, QWidget *parent) :
    QMenu(parent), m_option(option), m_fillFunc(fillFunc)
{
    setupUi(iconPath);
}

QAction *AppOptionMenu::addOption(const QString &text, int optionId)
{
    auto a = addAction(text);
    a->setData(optionId);
    a->setCheckable(true);
    a->setChecked(optionId == m_checkedOptionId);

    m_optionActions->addAction(a);

    return a;
}

void AppOptionMenu::setAppIdList(const QVector<qint64> &appIdList)
{
    m_appIdList = appIdList;
    m_checkedOptionId = commonOptionId();

    this->clear();

    m_fillFunc(*this);
}

void AppOptionMenu::setupUi(const QString &iconPath)
{
    setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    setIcon(IconCache::icon(iconPath));

    m_optionActions = new QActionGroup(this);

    connect(m_optionActions, &QActionGroup::triggered, this, [&](const QAction *a) {
        emit optionSelected(m_appIdList, quint8(a->data().toUInt()));
    });
}

int AppOptionMenu::commonOptionId() const
{
    int commonId = mixedOptionId;

    for (const qint64 appId : m_appIdList) {
        const int optionId = confAppManager()->appById(appId).*m_option;

        if (commonId != mixedOptionId && commonId != optionId)
            return mixedOptionId;

        commonId = optionId;
    }

    return commonId;
}
