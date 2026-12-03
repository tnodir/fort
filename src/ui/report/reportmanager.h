#ifndef REPORTMANAGER_H
#define REPORTMANAGER_H

#include <QObject>

#include <util/ioc/iocservice.h>

#include "reportbuilder.h"

QT_FORWARD_DECLARE_CLASS(QThread)

// Creates the archive of the diagnostic files for a bug report.
// The master writes it into its profile, then the UI copies it and adds its own files.
class ReportManager : public QObject, public IocService
{
    Q_OBJECT

public:
    // The results of the report's creation: else its id
    enum ReportResult : qint8 { ReportFailed = -1, ReportBusy = 0 };

    explicit ReportManager(QObject *parent = nullptr);

    bool isSaving() const { return !m_saveFilePath.isEmpty(); }

    void setUp() override;
    void tearDown() override;

    // Copies the master's report to the file and adds the user's files to it
    static bool copyReport(int reportId, const QString &filePath);

    // A control client's report, created by itself without the service's
    static bool createLocalReport(const QString &filePath);

signals:
    void reportCreated(int reportId, bool ok);

    void savingChanged();

public slots:
    // Returns the report's id or a ReportResult
    virtual int createReport();
    virtual void removeReport(int reportId);

    // The UI's report: creates the master's one, then copies it to the file
    void saveReport(const QString &filePath);

protected:
    void resetSaving();

private:
    void waitReportThread();
    void finishReport();

    void onReportCreated(int reportId, bool ok);

    void startCopy();
    void finishCopy();

    void setSaveFilePath(const QString &filePath);
    void finishSave(bool ok);

    static QString reportsPath();
    static QString reportFilePath(int reportId);

    static void removeReports(const QDateTime &olderThan);

private:
    bool m_reportOk = false;
    bool m_copyOk = false;

    int m_lastReportId = 0;
    int m_saveReportId = 0;

    QThread *m_reportThread = nullptr;
    QThread *m_copyThread = nullptr;

    QString m_saveFilePath;

    ReportCancel m_cancel;
};

#endif // REPORTMANAGER_H
