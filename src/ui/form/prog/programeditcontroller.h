#ifndef PROGRAMEDITCONTROLLER_H
#define PROGRAMEDITCONTROLLER_H

#include <conf/app.h>
#include <conf/publisher.h>
#include <form/basecontroller.h>

// The dialog's options of the Program's file, saved apart from the Program
struct ProgramFileOptions
{
    bool acceptFileChanges = false; // the mask's files' snapshots are forgotten

    Publisher publisher; // the Program's one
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

    // The file's change (of a mask's files, the alerted one's only) is accepted by default
    bool acceptFileChange() const { return m_acceptFileChange; }
    void setAcceptFileChange(bool v) { m_acceptFileChange = v; }

    // The Program's file is checked by VirusTotal at once, if the options allow it
    bool autoCheckVirusTotal() const { return m_autoCheckVirusTotal; }
    void setAutoCheckVirusTotal(bool v) { m_autoCheckVirusTotal = v; }

    // The alerted file's place and attributes are checked
    bool warnSuspiciousFile() const { return m_warnSuspiciousFile; }
    void setWarnSuspiciousFile(bool v) { m_warnSuspiciousFile = v; }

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
    void exactPathChanged(const QString &normPath); // empty for a wildcard or several programs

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
    bool m_autoCheckVirusTotal = false;
    bool m_warnSuspiciousFile = false;

    App m_app;
    QVector<qint64> m_appIdList;
};

#endif // PROGRAMEDITCONTROLLER_H
