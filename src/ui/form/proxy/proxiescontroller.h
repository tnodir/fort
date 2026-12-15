#ifndef PROXIESCONTROLLER_H
#define PROXIESCONTROLLER_H

#include <form/basecontroller.h>

class Proxy;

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
    void setDefaultProxy(int proxyId);
};

#endif // PROXIESCONTROLLER_H
