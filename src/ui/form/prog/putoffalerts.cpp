#include "putoffalerts.h"

#include <algorithm>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <stat/pendingconnmanager.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

using namespace Fort;

namespace {

qint64 pauseEndTime()
{
    return DateUtil::getUnixTime() + conf().askToConnectSeconds();
}

}

bool PutOffAlerts::PutOffApp::isNewAlert(const App &curApp) const
{
    return curApp.isAlertAsked() && (!alerted || alertFilePath != curApp.alertFilePath);
}

PutOffAlerts::PutOffAlerts(QObject *parent) : QObject(parent) { }

void PutOffAlerts::setUp()
{
    auto confAppManager = Fort::dependency<ConfAppManager>();

    connect(confAppManager, &ConfAppManager::appUpdated, this, &PutOffAlerts::updateAlerted);
    connect(confAppManager, &ConfAppManager::appsChanged, this, &PutOffAlerts::updateAlerted);
    connect(confAppManager, &ConfAppManager::appDeleted, this, &PutOffAlerts::putOffDeletedApp);
}

void PutOffAlerts::putOffApp(const ConnApp &app)
{
    addCurrentApp(app, pauseEndTime());
}

void PutOffAlerts::putOffAlert(const ConnApp &app)
{
    addCurrentApp(app);
}

void PutOffAlerts::removeApp(const ConnApp &app)
{
    m_apps.removeIf([&](const PutOffApp &v) { return v.app.isSameApp(app); });
}

// Its paused connections are left till their timeout, its alert is deleted
void PutOffAlerts::putOffDeletedApp(qint64 appId, const QString &appPath)
{
    addApp({ .endTime = pauseEndTime(), .app = { .confAppId = appId, .appPath = appPath } });
}

void PutOffAlerts::clear()
{
    m_apps.clear();
}

bool PutOffAlerts::hasAlertApp(bool withPutOff) const
{
    return !oldestConnApp({}, withPutOff).isNull() || alertAppId(withPutOff) != 0;
}

ConnApp PutOffAlerts::oldestConnApp(const ConnApp &exceptApp, bool withPutOff) const
{
    return pendingConnManager()->oldestConnApp([&](const ConnApp &app, qint64 lastConnTime) {
        return app.isSameApp(exceptApp) || (!withPutOff && isPutOff(app, lastConnTime));
    });
}

qint64 PutOffAlerts::alertAppId(bool withPutOff) const
{
    const auto appIdList = confAppManager()->alertedAppIds(/*onlyAsked=*/true);

    for (const qint64 appId : appIdList) {
        if (withPutOff || !isAlertPutOff(appId))
            return appId;
    }

    return 0;
}

void PutOffAlerts::addCurrentApp(const ConnApp &app, qint64 endTime)
{
    // The program may be added meanwhile
    const App curApp = confAppManager()->appByConnApp(app);

    addApp({ .alerted = curApp.isAlertAsked(),
            .endTime = endTime,
            .alertFilePath = curApp.alertFilePath,
            .app = curApp.connApp() });
}

void PutOffAlerts::addApp(const PutOffApp &putOffApp)
{
    if (putOffApp.app.isNull())
        return;

    const qint64 expireTime = PendingConnManager::expireTime();

    m_apps.removeIf([&](const PutOffApp &v) { return v.isExpired(expireTime); });

    removeApp(putOffApp.app);
    m_apps.append(putOffApp);
}

const PutOffAlerts::PutOffApp *PutOffAlerts::findApp(const ConnApp &app) const
{
    const auto it = std::find_if(m_apps.cbegin(), m_apps.cend(),
            [&](const PutOffApp &v) { return v.app.isSameApp(app); });

    return (it != m_apps.cend()) ? &*it : nullptr;
}

bool PutOffAlerts::isPutOff(const ConnApp &app, qint64 lastConnTime) const
{
    const PutOffApp *putOffApp = findApp(app);

    if (!putOffApp || lastConnTime > putOffApp->endTime)
        return false;

    return !putOffApp->isNewAlert(confAppManager()->appByConnApp(app));
}

bool PutOffAlerts::isAlertPutOff(qint64 appId) const
{
    const PutOffApp *putOffApp = findApp({ .confAppId = appId });

    return putOffApp && !putOffApp->isNewAlert(confAppManager()->appById(appId));
}

void PutOffAlerts::updateAlerted()
{
    // Answered elsewhere, e.g. in the Programs window, or alerted by another file
    m_apps.removeIf([](const PutOffApp &v) {
        if (!v.alerted)
            return false;

        const App curApp = confAppManager()->appById(v.app.confAppId);

        return !curApp.isAlertAsked() || v.isNewAlert(curApp);
    });
}
