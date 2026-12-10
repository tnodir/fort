#ifndef FILESIGNATUREFIELD_H
#define FILESIGNATUREFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>

QT_FORWARD_DECLARE_CLASS(QLabel)

// The file's signature apart from the Program's required publisher: its status, signer and root
class FileSignatureField : public QWidget
{
    Q_OBJECT

public:
    explicit FileSignatureField(QWidget *parent = nullptr);

    // Shown for a checked file
    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();

    QString signatureText() const;
    QString signatureToolTip() const;

private:
    AppInfo::SignStatus m_signStatus = AppInfo::SignNone;

    QLabel *m_labelSignature = nullptr;

    QString m_signerName;
    QString m_signerSubject;
    QString m_signerRoot;
};

#endif // FILESIGNATUREFIELD_H
