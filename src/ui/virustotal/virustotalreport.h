#ifndef VIRUSTOTALREPORT_H
#define VIRUSTOTALREPORT_H

#include <QCoreApplication>
#include <QString>
#include <QStringList>

// VirusTotal's answer about a file
class VirusTotalReport
{
    Q_DECLARE_TR_FUNCTIONS(VirusTotalReport)

public:
    enum Status : qint8 {
        StatusNone = 0, // not checked
        StatusFound,
        StatusNotFound, // unknown to VirusTotal
        StatusKeyRejected,
        StatusLimitExceeded,
        StatusError,
        StatusNoAnswer, // a network or TLS error
        StatusFileError, // the file can't be read or is changed meanwhile
        StatusRefused, // by the service: the client isn't validated by the password
    };

    // Else the found file has no engine's verdict yet
    bool isAnalyzed() const { return totalCount != 0; }

    int flaggedCount() const { return maliciousCount + suspiciousCount; }
    bool isFlagged() const { return flaggedCount() != 0; }

    // Else it's a failure
    bool isFileAnswer() const { return validSecs() != 0; }

    // How long the answer may be reused; 0, when it isn't about the file
    qint64 validSecs() const;

    // "3/72", or "?" without a verdict; empty for a failure
    QString resultText() const;
    // The status and its details, for the tool tips
    QString fullText() const;

private:
    QString statusText() const;
    QString detectionText() const;
    QStringList details() const;
    QString errorDetails() const;

public:
    Status status = StatusNone;

    quint16 maliciousCount = 0;
    quint16 suspiciousCount = 0;
    quint16 totalCount = 0; // of the engines which gave a verdict

    qint64 analysisTime = 0;
    qint64 checkTime = 0;
    qint64 retryTime = 0; // when the exceeded limit allows the next request; not cached

    QString errorText; // the server's message, or its HTTP status, or the network's error
};

#endif // VIRUSTOTALREPORT_H
