#include "virustotalreport.h"

#include <util/dateutil.h>

namespace {

inline constexpr qint64 DAY_SECS = 24 * 60 * 60;

QString localeUnixTime(qint64 unixTime)
{
    return DateUtil::localeDateTime(QDateTime::fromSecsSinceEpoch(unixTime));
}
}

qint64 VirusTotalReport::validSecs() const
{
    switch (status) {
    case StatusFound:
        return isAnalyzed() ? 7 * DAY_SECS : DAY_SECS;
    case StatusNotFound:
        return DAY_SECS;
    default:
        return 0;
    }
}

QString VirusTotalReport::resultText() const
{
    if (!isFileAnswer())
        return {};

    if (!isAnalyzed())
        return "?";

    return QString("%1/%2").arg(QString::number(flaggedCount()), QString::number(totalCount));
}

QString VirusTotalReport::fullText() const
{
    return (QStringList(statusText()) + details()).join('\n');
}

QString VirusTotalReport::statusText() const
{
    // Sync with enum Status
    const QStringList texts = {
        tr("No API key"),
        detectionText(),
        tr("Unknown to VirusTotal"),
        tr("API key is rejected"),
        tr("Request limit is exceeded"),
        tr("Check failed"),
        tr("Check failed: no answer"),
        tr("Cannot read the file"),
        tr("Service requires the password"),
    };

    return texts.value(status);
}

QString VirusTotalReport::detectionText() const
{
    if (!isAnalyzed()) {
        return tr("Not analyzed yet");
    }

    return tr("Flagged by %1 of %2 engines")
            .arg(QString::number(flaggedCount()), QString::number(totalCount));
}

QStringList VirusTotalReport::details() const
{
    QStringList lines;

    if (status == StatusNone) {
        lines.append(tr("Enter the VirusTotal API key in the Options window"));
    }

    if (isAnalyzed()) {
        lines.append(tr("Malicious: %1, suspicious: %2")
                        .arg(QString::number(maliciousCount), QString::number(suspiciousCount)));
    }

    if (analysisTime != 0) {
        lines.append(tr("Analyzed: %1").arg(localeUnixTime(analysisTime)));
    }

    // It may be kept from an earlier check
    if (isFileAnswer()) {
        lines.append(tr("Checked: %1").arg(localeUnixTime(checkTime)));
    }

    if (retryTime != 0) {
        lines.append(tr("Try again after: %1").arg(localeUnixTime(retryTime)));
    }

    // The server's text isn't shown as a rich one: not on the first line
    if (!errorText.isEmpty()) {
        lines.append(errorDetails());
    }

    return lines;
}

QString VirusTotalReport::errorDetails() const
{
    QString text = tr("Error:") + '\n' + errorText;

    if (status == StatusNoAnswer) {
        text += "\n\n" + tr("The request is sent by FortFirewall.exe: it must be allowed");
    }

    return text;
}
