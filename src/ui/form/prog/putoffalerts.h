#ifndef PUTOFFALERTS_H
#define PUTOFFALERTS_H

#include <QObject>
#include <QVector>

#include <util/classhelpers.h>
#include <util/conf/connapp.h>

class App;

// The programs not shown by the Alert Program window on its own: closed by the user without an
// answer or deleted. They are shown again by a new alert or by a connection paused after the pause.
class PutOffAlerts : public QObject
{
    Q_OBJECT

public:
    explicit PutOffAlerts(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(PutOffAlerts)

    void setUp();

    // The app is as it was shown: the alert's file may be replaced meanwhile

    // For the pause of askToConnectSeconds
    void putOffApp(const App &app);

    // The current alert only: the program's next paused connection is shown at once
    void putOffAlert(const App &app);

    // The answered program: its new alert or paused connection is shown at once
    void removeApp(const ConnApp &app);

    void clear();

    // Any program to show: with pending connections or alerted
    bool hasAlertApp(bool withPutOff = false) const;

    // The oldest pending connection's program, null, when none
    ConnApp oldestConnApp(const ConnApp &exceptApp = {}, bool withPutOff = false) const;

    // The last alerted program, 0, when none
    qint64 alertAppId(bool withPutOff = false) const;

private:
    struct PutOffApp
    {
        // The connections paused in the pause are timed out too, no alert to put off
        bool isExpired(qint64 expireTime) const { return !alerted && endTime <= expireTime; }

        // Alerted after it was put off or by another file
        bool isNewAlert(const App &curApp) const;

        bool alerted = false; // when put off: another alert is a new one
        qint64 endTime = 0;
        QString alertFilePath; // the shown one
        ConnApp app;
    };

    void putOffDeletedApp(qint64 appId, const QString &appPath);

    void addCurrentApp(const App &app, qint64 endTime = 0);
    void addApp(const PutOffApp &putOffApp);

    const PutOffApp *findApp(const ConnApp &app) const;
    bool isPutOff(const ConnApp &app, qint64 lastConnTime) const;
    bool isAlertPutOff(qint64 appId) const;

    void updateAlerted();

private:
    QVector<PutOffApp> m_apps;
};

#endif // PUTOFFALERTS_H
