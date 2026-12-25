#include "virustotalutil.h"

#include <QLoggingCategory>
#include <QVariantMap>

#include <util/json/jsonutil.h>

namespace {

const QLoggingCategory LC("virusTotal.util");

bool parseFile(const QVariantMap &map, VirusTotalReport &report)
{
    const QVariantMap attributes = map["data"].toMap()["attributes"].toMap();
    if (attributes.isEmpty())
        return false;

    // The other engines timed out, failed or don't support the file's type
    const QVariantMap stats = attributes["last_analysis_stats"].toMap();
    const int maliciousCount = stats["malicious"].toInt();
    const int suspiciousCount = stats["suspicious"].toInt();
    const int cleanCount = stats["undetected"].toInt() + stats["harmless"].toInt();

    report.maliciousCount = quint16(maliciousCount);
    report.suspiciousCount = quint16(suspiciousCount);
    report.totalCount = quint16(maliciousCount + suspiciousCount + cleanCount);
    report.analysisTime = attributes["last_analysis_date"].toLongLong();

    return true;
}

VirusTotalReport::Status errorStatus(int statusCode, const QString &errorCode)
{
    switch (statusCode) {
    case 401:
        return VirusTotalReport::StatusKeyRejected;
    case 404:
        // Else it isn't about the file
        return (errorCode == "NotFoundError") ? VirusTotalReport::StatusNotFound
                                              : VirusTotalReport::StatusError;
    case 429:
        return VirusTotalReport::StatusLimitExceeded;
    default:
        return VirusTotalReport::StatusError;
    }
}

QString errorText(int statusCode, const QString &errorMessage)
{
    return errorMessage.isEmpty() ? QString("HTTP %1").arg(statusCode) : errorMessage;
}

}

VirusTotalReport VirusTotalUtil::parseReply(int statusCode, const QByteArray &data)
{
    VirusTotalReport report;

    if (statusCode == 0) {
        report.status = VirusTotalReport::StatusNoAnswer;
        return report;
    }

    // The data may be partial, when the reply was interrupted
    QString jsonError;
    const QVariantMap map = JsonUtil::jsonToVariant(data, jsonError).toMap();
    if (!jsonError.isEmpty()) {
        qCWarning(LC) << "JSON error:" << statusCode << jsonError;
    }

    if (statusCode == 200 && parseFile(map, report)) {
        report.status = VirusTotalReport::StatusFound;
        return report;
    }

    const QVariantMap error = map["error"].toMap();

    report.status = errorStatus(statusCode, error["code"].toString());

    if (report.status != VirusTotalReport::StatusNotFound) {
        report.errorText = errorText(statusCode, error["message"].toString());
    }

    return report;
}
