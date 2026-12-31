#ifndef APPINFO_H
#define APPINFO_H

#include <QCoreApplication>
#include <QDateTime>
#include <QObject>

#include <conf/publisher.h>
#include <virustotal/virustotalreport.h>

struct AppFileSnapshot;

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
    // Not verified yet; the unchanged file's result may change, when it isn't a valid signature
    bool isSignOutdated() const;

    bool isValid() const { return iconId != 0; }

    // The product's name and version
    QString productText() const;

    // Else only the version info and the file key are read
    bool isSignChecked() const { return signStatus != SignNone; }
    bool isSignValid() const { return signStatus == SignValid; }
    // The valid signature's publisher, without an id
    Publisher signPublisher() const;

    // Else it's not checked yet, locked, deleted or the Service has no access to it
    bool isFileRead() const
    {
        return isSignChecked() && (fileKey.fileId != 0 || !fileHash.isEmpty());
    }
    // The file's lookup couldn't read it
    bool isFileReadFailed() const { return signStatus == SignError && !isFileRead(); }

    AppFileSnapshot fileSnapshot() const;

    static QString signStatusText(SignStatus signStatus);
    // The limit of the files' checks, for the tool tips
    static QString overwrittenFileText();

public:
    bool fileExists = true; // transient
    bool isSignLookedUp = false; // transient: by AppInfoCache::appInfo()

    SignStatus signStatus = SignNone;

    qint64 iconId = 0;

    AppFileKey fileKey;

    QDateTime fileModTime;
    QDateTime signCheckTime;

    QByteArray fileHash; // Authenticode digest
    QByteArray contentHash; // the whole file's SHA-256, by AppInfoManager::loadContentHash() only

    // The last answer about the content, by AppInfoManager::saveVirusTotalReport() only
    VirusTotalReport virusTotalReport;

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
