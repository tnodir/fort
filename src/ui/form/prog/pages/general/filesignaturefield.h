#ifndef FILESIGNATUREFIELD_H
#define FILESIGNATUREFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)

// The file's signature: its signer or status
class FileSignatureField : public QWidget
{
    Q_OBJECT

public:
    explicit FileSignatureField(QWidget *parent = nullptr);

    // Empty for a not checked file
    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();

    QString signatureText() const;
    QString signatureToolTip() const;

private:
    AppInfo::SignStatus m_signStatus = AppInfo::SignNone;

    QLabel *m_iconSignature = nullptr;
    QLineEdit *m_lineSignature = nullptr;

    QString m_signerName;
    QString m_signerSubject;
    QString m_signerRoot;

    Publisher m_publisher; // of the valid signature
};

#endif // FILESIGNATUREFIELD_H
