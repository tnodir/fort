#ifndef PROXIESCONTROLLER_H
#define PROXIESCONTROLLER_H

#include <form/basecontroller.h>

class Proxy;
struct DefaultProxy;

class ProxiesController : public BaseController
{
    Q_OBJECT

public:
    explicit ProxiesController(QObject *parent = nullptr);

protected:
    QString errorTitle() const override;

public slots:
    bool addOrUpdateProxy(Proxy &proxy);
    void deleteProxy(int proxyId);
    bool updateProxyName(int proxyId, const QString &name);
    void setDefaultProxyId(int proxyId);
    void setDefaultProxyAllPrograms(bool allPrograms);

private:
    void setDefaultProxy(const DefaultProxy &defaultProxy);
};

#endif // PROXIESCONTROLLER_H
