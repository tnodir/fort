#ifndef BINDSCONTROLLER_H
#define BINDSCONTROLLER_H

#include <form/basecontroller.h>

class Bind;

class BindsController : public BaseController
{
    Q_OBJECT

public:
    explicit BindsController(QObject *parent = nullptr);

protected:
    QString errorTitle() const override;

public slots:
    bool addOrUpdateBind(Bind &bind);
    void deleteBind(int bindId);
};

#endif // BINDSCONTROLLER_H
