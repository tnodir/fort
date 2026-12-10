#ifndef PROGRAMEDITCONTROLLER_H
#define PROGRAMEDITCONTROLLER_H

#include <conf/app.h>
#include <conf/publisher.h>
#include <form/basecontroller.h>

class ProgramEditController : public BaseController
{
    Q_OBJECT

public:
    explicit ProgramEditController(QObject *parent = nullptr);

    const App &app() const { return m_app; }

    bool isWildcard() const { return m_isWildcard; }
    bool isNew() const { return !m_app.isValid(); }
    bool isNewOrAlerted() const { return isNew() || m_app.alerted; }
    bool isSingleSelection() const { return m_appIdList.size() <= 1; }

    // The file's change is accepted by default
    bool acceptFileChange() const { return m_acceptFileChange; }
    void setAcceptFileChange(bool v) { m_acceptFileChange = v; }

    // A new or alerted Program's file publisher may be allowed instead
    bool offerAllowPublisher() const { return m_offerAllowPublisher; }
    void setOfferAllowPublisher(bool v) { m_offerAllowPublisher = v; }

    void initialize(const App &app, const QVector<qint64> &appIdList = {});

signals:
    void initializePage(const App &app);

    void validateFields(bool &ok);
    void fillApp(App &app);
    void fillAppFile(App &app, Publisher &publisher);

    void closeOnSave();
    void closeDialog();

    void allowToggled(bool allowed);

    void isWildcardSwitched();

public slots:
    void closeWindow();

    void switchWildcard();

    void saveChanges();

    bool addOrUpdateApp(App &app, bool onlyUpdate = false);
    bool updateApp(App &app);
    bool updateAppName(qint64 appId, const QString &appName);

    void warnDangerousOption() const;
    void warnRestartNeededOption() const;

private:
    bool save();

    bool addAppPublisher(App &app, Publisher &publisher);

    bool saveSingle(App &app);
    bool saveApp(App &app);
    bool saveMulti(App &app);

    void showSaveAppError() const;

    bool checkValidateFields();

private:
    bool m_isWildcard = false;
    bool m_acceptFileChange = false;
    bool m_offerAllowPublisher = false;

    App m_app;
    QVector<qint64> m_appIdList;
};

#endif // PROGRAMEDITCONTROLLER_H
