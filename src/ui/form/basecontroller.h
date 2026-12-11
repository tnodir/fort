#ifndef BASECONTROLLER_H
#define BASECONTROLLER_H

#include <QObject>

class BaseController : public QObject
{
    Q_OBJECT

public:
    explicit BaseController(QObject *parent = nullptr);

signals:
    void retranslateUi();

protected:
    virtual QString errorTitle() const { return {}; }

    bool checkResult(bool ok, const QString &errorMessage) const;
};

#endif // BASECONTROLLER_H
