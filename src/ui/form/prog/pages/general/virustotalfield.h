#ifndef VIRUSTOTALFIELD_H
#define VIRUSTOTALFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>

QT_FORWARD_DECLARE_CLASS(QToolButton)

// The file's report on VirusTotal by its SHA-256, the file isn't sent: opened in the browser
class VirusTotalField : public QWidget
{
    Q_OBJECT

public:
    explicit VirusTotalField(QWidget *parent = nullptr);

    // Shown for an existing file: the exact path's one or the mask's alerted one
    void setAppInfo(
            const AppInfo &appInfo, const QString &filePath, const QString &maskFilePath = {});

public slots:
    void retranslateUi();

private:
    void setupController();

    void setupUi();

    void updateMaskFilePath(const QString &maskFilePath);
    bool updateFilePath(const QString &filePath);

    void setReportWaited(bool v);
    void lookupReport();
    void openReport(const QString &filePath, const QByteArray &contentHash);
    void onReportLookupsLost();

    QString fileToolTip(const QString &text) const;

private:
    bool m_isReportWaited = false; // till its file's hash is calculated

    QToolButton *m_btOpenReport = nullptr;

    QString m_filePath;
    QString m_maskFilePath; // the mask's file in its actual case, to show it only
};

#endif // VIRUSTOTALFIELD_H
