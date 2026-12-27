#ifndef PROGRAMSCONTROLLER_H
#define PROGRAMSCONTROLLER_H

#include "programeditcontroller.h"

class AppListModel;

class ProgramsController : public BaseController
{
    Q_OBJECT

public:
    explicit ProgramsController(QObject *parent = nullptr);

    AppListModel *appListModel() const { return m_appListModel; }

    void initialize();

public slots:
    void updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action);
    void updateAppsTimer(const QVector<qint64> &appIdList, int minutes);
    void updateAppsGroup(const QVector<qint64> &appIdList, quint8 groupId, bool enabled);
    void addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId);
    void updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId);
    void updateAppsBind(const QVector<qint64> &appIdList, quint8 bindId);
    void deleteApps(const QVector<qint64> &appIdList);
    void deleteAlertedApps();
    void clearAlerts();
    void purgeApps();

private:
    AppListModel *m_appListModel = nullptr;
};

#endif // PROGRAMSCONTROLLER_H
