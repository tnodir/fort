#ifndef SERVICEINFOMANAGER_H
#define SERVICEINFOMANAGER_H

#include <QHash>

#include <util/ioc/iocservice.h>
#include <util/service/serviceinfo.h>

class ServiceListMonitor;
class ServiceMonitor;

class ServiceInfoManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit ServiceInfoManager(QObject *parent = nullptr);

    void setUp() override;

    static QVector<ServiceInfo> loadServiceInfoList(
            ServiceInfo::State state = ServiceInfo::StateAll, bool displayName = true);

    // The running services' names by their processes' PIDs
    static QHash<quint32, QStringList> loadProcessServiceNames();

    static QVector<ServiceInfo> ownProcessServices(
            const QVector<ServiceInfo> &serviceInfoList, int &processCount);

    // The services, whose traffic can't be told from the other services' one: they share or, when
    // stopped, will share a process
    static QVector<ServiceInfo> servicesToTrack(const QVector<ServiceInfo> &serviceInfoList);

    static QString getSvcHostServiceDll(const QString &serviceName);

signals:
    void servicesStarted(const QVector<ServiceInfo> &services, int runningServicesCount);

public slots:
    virtual void trackService(const QString &serviceName);
    virtual void revertService(const QString &serviceName);
    virtual bool restartService(const QString &serviceName);

    void repairTrackedServices(const QVector<ServiceInfo> &serviceInfoList);
    void monitorServices(const QVector<ServiceInfo> &serviceInfoList);

protected:
    virtual void setupServiceListMonitor();
    void setupServiceMonitor(const QString &serviceName);

    bool isServiceMonitoring(const QString &serviceName) const;
    void startServiceMonitor(ServiceMonitor *serviceMonitor);
    void stopServiceMonitor(ServiceMonitor *serviceMonitor);

private:
    void startStoppedService(const QString &serviceName, int checkCount);

    void onServicesCreated(const QStringList &serviceNames);
    void onServiceStateChanged(ServiceMonitor *serviceMonitor);
    void onServiceStarted(ServiceMonitor *serviceMonitor);

private:
    ServiceListMonitor *m_serviceListMonitor = nullptr;
    QHash<QString, ServiceMonitor *> m_serviceMonitors;
};

#endif // SERVICEINFOMANAGER_H
