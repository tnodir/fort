#ifndef PROGRAMEDITCONTROLLER_H
#define PROGRAMEDITCONTROLLER_H

#include <conf/app.h>
#include <conf/publisher.h>
#include <form/basecontroller.h>

// The dialog's options of the Program's file, saved apart from the Program
struct ProgramFileOptions
{
    bool trustPublisher = false; // the file's publisher is trusted
    bool acceptFileChanges = false; // the mask's files' snapshots are forgotten

    Publisher publisher; // the Program's required one
    Publisher filePublisher; // the file's one, with its root
};

class ProgramEditController : public BaseController
{
    Q_OBJECT

public:
    explicit ProgramEditController(QObject *parent = nullptr);

    const App &app() const { return m_app; }

    bool isWildcard() const { return m_isWildcard; }
    bool isNew() const { return !m_app.isValid(); }
    bool isSingleSelection() const { return m_appIdList.size() <= 1; }

    // The file's change (a mask's files' changes) is accepted by default
    bool acceptFileChange() const { return m_acceptFileChange; }
    void setAcceptFileChange(bool v) { m_acceptFileChange = v; }

    // The Program's file publisher may be trusted
    bool offerTrustPublisher() const { return m_offerTrustPublisher; }
    void setOfferTrustPublisher(bool v) { m_offerTrustPublisher = v; }

    // The Program's file is checked by VirusTotal at once, if the options allow it
    bool autoCheckVirusTotal() const { return m_autoCheckVirusTotal; }
    void setAutoCheckVirusTotal(bool v) { m_autoCheckVirusTotal = v; }

    void initialize(const App &app, const QVector<qint64> &appIdList = {});

signals:
    void initializePage(const App &app);

    void validateFields(bool &ok);
    void fillApp(App &app);
    void fillAppFile(App &app, ProgramFileOptions &opt);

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
    void updateFileSnapshot();

    bool save();

    bool addAppPublisher(App &app, Publisher &publisher, const Publisher &knownPublisher);
    void revertAppPublisher(const Publisher &knownPublisher, const Publisher &publisher);

    bool saveSingleWithFile(App &app);
    bool saveFileOptions(const App &app, const ProgramFileOptions &opt);
    bool saveSingle(App &app);
    bool saveApp(App &app);
    bool saveMulti(App &app);

    void showSaveAppError() const;

    bool checkValidateFields();

private:
    bool m_isWildcard = false;
    bool m_acceptFileChange = false;
    bool m_offerTrustPublisher = false;
    bool m_autoCheckVirusTotal = false;

    App m_app;
    QVector<qint64> m_appIdList;
};

#endif // PROGRAMEDITCONTROLLER_H
