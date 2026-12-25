#ifndef VIRUSTOTALFIELD_H
#define VIRUSTOTALFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <virustotal/virustotalreport.h>

QT_FORWARD_DECLARE_CLASS(QToolButton)

// The file's report on VirusTotal by its SHA-256, the file isn't sent: opened in the browser or,
// by the API key, shown here
class VirusTotalField : public QWidget
{
    Q_OBJECT

public:
    explicit VirusTotalField(QWidget *parent = nullptr);

    void initialize(bool autoCheck);

    // Shown for an existing file: the exact path's one or the mask's alerted one
    void setAppInfo(
            const AppInfo &appInfo, const QString &filePath, const QString &maskFilePath = {});

public slots:
    void retranslateUi();

protected:
    void changeEvent(QEvent *event) override;

private:
    enum CheckState : qint8 {
        CheckNone = 0,
        CheckStarted,
        CheckFinished,
    };

    void setupController();

    void setupUi();

    void retranslateCheckButton();
    void updateCheckColor();

    void updateMode();
    void onIniChanged();

    void updateMaskFilePath(const QString &maskFilePath);
    bool updateFilePath(const QString &filePath);
    bool updateFileKey(const AppFileKey &fileKey);

    void resetCheck();
    void autoCheckFile();
    void checkFile(bool refresh = false);
    void recheckFile();
    void onCheckFinished(const QString &filePath, const VirusTotalReport &report);

    void setReportWaited(bool v);
    void lookupReport();
    void openReport(const QString &filePath, const QByteArray &contentHash);
    void onReportLookupsLost();

    bool isCheckFailed() const;
    bool isFlagged() const;

    QString checkText() const;
    QString checkToolTip() const;
    QString checkDetails() const;
    QString reportText() const;
    QString detectionText() const;
    QStringList reportDetails() const;
    QString errorDetails() const;

    QString fileToolTip(const QString &text) const;

private:
    bool m_autoCheck = false; // by the options' mode too
    bool m_isReportWaited = false; // till its file's hash is calculated

    CheckState m_checkState = CheckNone;

    QToolButton *m_btOpenReport = nullptr;
    QToolButton *m_btCheck = nullptr;

    QString m_filePath;
    QString m_maskFilePath; // the mask's file in its actual case, to show it only

    AppFileKey m_fileKey;

    VirusTotalReport m_report;
};

#endif // VIRUSTOTALFIELD_H
