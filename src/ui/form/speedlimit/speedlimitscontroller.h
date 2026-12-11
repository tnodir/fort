#ifndef SPEEDLIMITSCONTROLLER_H
#define SPEEDLIMITSCONTROLLER_H

#include <form/basecontroller.h>

class SpeedLimit;

class SpeedLimitsController : public BaseController
{
    Q_OBJECT

public:
    explicit SpeedLimitsController(QObject *parent = nullptr);

protected:
    QString errorTitle() const override;

public slots:
    bool addOrUpdateSpeedLimit(SpeedLimit &limit);
    void deleteSpeedLimit(int limitId);
    bool updateSpeedLimitName(int limitId, const QString &name);

    void readSpeedLimitStatus();
    void clearSpeedLimitStatus();
};

#endif // SPEEDLIMITSCONTROLLER_H
