#include "lookupmenu.h"

#include <algorithm>

#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/osutil.h>

using namespace Fort;

namespace {

QString connPortText(const Conn &conn)
{
    return NetUtil::hasPorts(conn.ipProto) ? QString::number(conn.targetPort()) : QString();
}

QString connValueText(const Conn &conn, LookupService::Type type)
{
    switch (type) {
    case LookupService::TypeIp:
        return NetFormatUtil::ipToText(conn.remoteIp, conn.isIPv6);
    case LookupService::TypeHost:
        return hostInfoCache()->remoteHostName(conn, /*cachedOnly=*/true);
    case LookupService::TypePort:
        return connPortText(conn);
    default:
        return {};
    }
}

QUrl serviceUrl(const LookupService &service, const std::optional<Conn> &conn)
{
    return conn ? service.valueUrl(connValueText(*conn, service.type)) : QUrl();
}

}

LookupMenu::LookupMenu(const std::function<std::optional<Conn>()> &connFunc, QWidget *parent) :
    QMenu(parent),
    m_connFunc(connFunc),
    m_services(LookupService::fromTexts(iniUser().lookupServices()))
{
    setupUi();

    connect(this, &QMenu::aboutToShow, this, &LookupMenu::updateActions);
}

void LookupMenu::retranslateUi()
{
    setTitle(tr("Lookup"));
}

void LookupMenu::setConnSelected(bool selected)
{
    menuAction()->setEnabled(selected && !isEmpty());
}

void LookupMenu::setupUi()
{
    setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    setIcon(IconCache::icon(":/icons/magnifier.png"));

    setupActions();
}

void LookupMenu::setupActions()
{
    for (int i = 0; i < m_services.size(); ++i) {
        addServiceAction(i);
    }

    setupIpShortcut();
}

void LookupMenu::addServiceAction(int index)
{
    QAction *a = addAction(ControlUtil::escapeMnemonic(m_services[index].name));

    connect(a, &QAction::triggered, this, [this, index] {
        // Qt 6.1 doesn't check the menu for its action's shortcut
        if (!menuAction()->isVisible())
            return;

        const QUrl url = serviceUrl(m_services[index], m_connFunc());

        if (!url.isEmpty()) {
            OsUtil::openUrl(url);
        }
    });
}

void LookupMenu::setupIpShortcut()
{
    const auto it = std::ranges::find(m_services, LookupService::TypeIp, &LookupService::type);
    if (it == m_services.end())
        return;

    QAction *a = actions().at(std::distance(m_services.begin(), it));
    a->setObjectName("actLookupIp");
    a->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_L);
}

void LookupMenu::updateActions()
{
    const std::optional<Conn> conn = m_connFunc();
    const QList<QAction *> actions = this->actions();

    for (int i = 0; i < actions.size(); ++i) {
        actions[i]->setEnabled(!serviceUrl(m_services[i], conn).isEmpty());
    }
}
