#ifndef VIRUSTOTALFIELD_H
#define VIRUSTOTALFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <virustotal/virustotalreport.h>

QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QToolButton)

// The file's report on VirusTotal by its SHA-256, the file isn't sent: opened in the browser or,
// by the API key, shown here
class VirusTotalField : public QWidget
{
    Q_OBJECT

public:
    explicit VirusTotalField(QWidget *parent = nullptr);

    void initialize(bool autoCheck);

    // Shown for an existing file
    void setAppInfo(const AppInfo &appInfo, const QString &filePath);

public slots:
    void retranslateUi();

private:
    enum CheckState : qint8 {
        CheckNone = 0,
        CheckStarted,
        CheckFinished,
    };

    void setupController();

    void setupUi();

    void retranslateLabelReport();

    void updateMode();
    void onIniChanged();

    bool updateFilePath(const QString &filePath);
    bool updateFileKey(const AppFileKey &fileKey);

    void resetCheck();
    void autoCheckFile();
    void checkFile(bool refresh = false);
    void recheckFile();
    void onCheckFinished(const QString &filePath, const VirusTotalReport &report);

    void lookupReport();
    void openReport(const QString &filePath, const QByteArray &contentHash);
    void onReportLookupsLost();

    QString checkText() const;
    QString reportText() const;
    QString detectionText() const;
    QString reportToolTip() const;
    QString errorToolTip() const;

private:
    bool m_autoCheck = false; // by the options' mode too
    bool m_isReportWaited = false; // till its file's hash is calculated

    CheckState m_checkState = CheckNone;

    QToolButton *m_btOpenReport = nullptr;
    QToolButton *m_btCheck = nullptr;
    QLabel *m_labelReport = nullptr;

    QString m_filePath;

    AppFileKey m_fileKey;

    VirusTotalReport m_report;
};

#endif // VIRUSTOTALFIELD_H
