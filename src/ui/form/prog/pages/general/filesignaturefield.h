#ifndef FILESIGNATUREFIELD_H
#define FILESIGNATUREFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>

QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)
QT_FORWARD_DECLARE_CLASS(QToolButton)

// The file's signature: its signer or status, a valid one's publisher may be added
class FileSignatureField : public QWidget
{
    Q_OBJECT

public:
    explicit FileSignatureField(QWidget *parent = nullptr);

    // Empty for a not checked file, "Checking…" till the started check's end
    void setAppInfo(const AppInfo &appInfo);

    static QString signatureToolTip(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();
    void setupController();

    void addPublisherDialog();

    QString signatureText() const;

private:
    QLabel *m_iconSignature = nullptr;
    QLineEdit *m_lineSignature = nullptr;
    QToolButton *m_btAddPublisher = nullptr;

    AppInfo m_appInfo;
};

#endif // FILESIGNATUREFIELD_H
