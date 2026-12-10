#ifndef APPINFO_H
#define APPINFO_H

#include <QCoreApplication>
#include <QDateTime>
#include <QObject>

// The identity of a file's content: its USN changes on every write and can't be set back; without
// USN (FAT, a volume without the journal) the file's modification time is compared too
struct AppFileKey
{
    bool hasUsn() const { return usn != 0; }

    bool isSameFile(const AppFileKey &o) const
    {
        return fileId == o.fileId && volumeSerial == o.volumeSerial;
    }

    bool isSameContent(const AppFileKey &o) const
    {
        return usn == o.usn && size == o.size && isSameFile(o);
    }

    quint32 volumeSerial = 0;
    qint64 size = 0;
    qint64 usn = 0;
    quint64 fileId = 0;
};

class AppInfo
{
    Q_DECLARE_TR_FUNCTIONS(AppInfo)

public:
    enum SignStatus : qint8 {
        SignNone = 0, // not verified
        SignUnsigned,
        SignValid,
        SignInvalid,
        SignUntrusted,
        SignError,
    };

    QString filePath(const QString &appPath) const;
    bool checkFileModified(const QString &appPath);
    bool checkFileChanged(const QString &appPath);

    bool isValid() const { return iconId != 0; }

    bool isSignValid() const { return signStatus == SignValid; }

    static QString signStatusText(SignStatus signStatus);

public:
    bool fileExists = true; // transient

    SignStatus signStatus = SignNone;

    qint64 iconId = 0;

    AppFileKey fileKey;

    QDateTime fileModTime;
    QDateTime signCheckTime;

    QByteArray fileHash; // Authenticode digest

    QString altPath;
    QString fileDescription;
    QString companyName;
    QString productName;
    QString productVersion;
    QString signer; // the signing certificate's subject: CN, O, C
    QString signerName;
    QString signerSubject;
    QByteArray signerRoot; // the SHA-1 thumbprint of the signer's chain's root
};

Q_DECLARE_METATYPE(AppInfo)

#endif // APPINFO_H
