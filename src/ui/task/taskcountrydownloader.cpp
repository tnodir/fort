#include "taskcountrydownloader.h"

#include <QLoggingCategory>

#include <util/fileutil.h>
#include <util/net/netdownloader.h>

namespace {

const QLoggingCategory LC("task.countryDownloader");

QString monthNumberText(const QDate &month)
{
    return QString("%1").arg(month.month(), 2, 10, QLatin1Char('0'));
}

QString monthText(const QDate &month)
{
    return QString::number(month.year()) + '-' + monthNumberText(month);
}

}

QString CountryDbError::text() const
{
    switch (code) {
    case ErrorRead:
        return "Cannot read the file";
    case ErrorDownload:
        return (statusCode == 0) ? "Download failed"
                                 : QString("Download failed (HTTP %1)").arg(statusCode);
    case ErrorTable:
        return CountryTableBuilder::errorLineText(tableCode, lineNo);
    case ErrorWrite:
        return "Cannot write the table's file";
    default:
        return {};
    }
}

TaskCountryDownloader::TaskCountryDownloader(QObject *parent) : TaskDownloader(parent) { }

bool TaskCountryDownloader::isMonthlyUrl(const QString &url)
{
    return url.contains("{YYYY}") && url.contains("{MM}");
}

bool TaskCountryDownloader::setupDownloader()
{
    TaskDownloader::setupDownloader();

    if (isLocalFileUrl(m_url)) {
        loadLocalFile();
        return false;
    }

    if (isMonthlyUrl(m_url)) {
        return setupMonthlyDownload();
    }

    setupConditionalDownload();

    return true;
}

void TaskCountryDownloader::downloadFinished(const QByteArray &data, bool success)
{
    if (success) {
        startStoreDownloaded(data);
        return;
    }

    const int statusCode = downloader()->statusCode();

    if (handleDownloadFailure(statusCode))
        return;

    finishError(CountryDbError::ErrorDownload, statusCode);
}

bool TaskCountryDownloader::storeData(const QByteArray &data)
{
    CountryTableBuilder builder;

    if (!builder.fromCsv(data)) {
        qCWarning(LC) << builder.errorLineAndMessage();

        m_error.code = CountryDbError::ErrorTable;
        m_error.tableCode = builder.errorCode();
        m_error.lineNo = builder.errorLineNo();
        return false;
    }

    if (!writeTable(builder.table())) {
        qCWarning(LC) << "Cannot write the table:" << m_tableFilePath;

        m_error.code = CountryDbError::ErrorWrite;
        return false;
    }

    m_info.url = m_url;

    m_changed = true;

    qCDebug(LC) << "Stored: IPv4" << builder.ip4Count() << "IPv6" << builder.ip6Count();

    return true;
}

bool TaskCountryDownloader::storeFile(const QString &filePath)
{
    const auto data = FileUtil::readFileData(filePath, CountryTableBuilder::maxCsvSize + 1);
    if (data.isEmpty()) {
        m_error.code = CountryDbError::ErrorRead;
        return false;
    }

    return storeData(data);
}

bool TaskCountryDownloader::hasTable() const
{
    return FileUtil::fileExists(m_tableFilePath);
}

bool TaskCountryDownloader::hasTableOfUrl() const
{
    return isInfoOfUrl() && hasTable();
}

void TaskCountryDownloader::loadLocalFile()
{
    const auto fileModTime = FileUtil::fileModTime(m_url);

    if (m_info.sourceModTime == fileModTime && hasTableOfUrl()) {
        finish(/*success=*/true);
        return;
    }

    m_info = {};
    m_info.sourceModTime = fileModTime;

    startStoreFile(m_url);
}

bool TaskCountryDownloader::setupMonthlyDownload()
{
    const QDate today = QDateTime::currentDateTimeUtc().date();

    m_month = QDate(today.year(), today.month(), 1);

    if (m_info.month == monthText(m_month) && hasTableOfUrl()) {
        finish(/*success=*/true);
        return false;
    }

    setMonthUrl();

    return true;
}

void TaskCountryDownloader::setupConditionalDownload()
{
    downloader()->setUrl(m_url);

    if (!hasTableOfUrl())
        return;

    QList<QNetworkReply::RawHeaderPair> headers;

    if (!m_info.eTag.isEmpty()) {
        headers.append({ "If-None-Match", m_info.eTag.toLatin1() });
    }
    if (!m_info.lastModified.isEmpty()) {
        headers.append({ "If-Modified-Since", m_info.lastModified.toLatin1() });
    }

    downloader()->setRequestHeaders(headers);
}

void TaskCountryDownloader::setMonthUrl()
{
    QString url = m_url;
    url.replace("{YYYY}", QString::number(m_month.year()));
    url.replace("{MM}", monthNumberText(m_month));

    downloader()->setUrl(url);
}

bool TaskCountryDownloader::handleDownloadFailure(int statusCode)
{
    // Not modified
    if (statusCode == 304 && hasTable()) {
        finish(/*success=*/true);
        return true;
    }

    if (statusCode != 404 || !isMonthlyUrl(m_url))
        return false;

    // The month's file isn't published yet: retried by the next run
    if (hasTableOfUrl()) {
        finish(/*success=*/true);
        return true;
    }

    // No table at all: the previous month's file
    if (m_monthFallback)
        return false;

    m_monthFallback = true;
    m_month = m_month.addMonths(-1);

    setMonthUrl();
    startDownloader();

    return true;
}

void TaskCountryDownloader::startStoreDownloaded(const QByteArray &data)
{
    m_info = {};

    if (isMonthlyUrl(m_url)) {
        m_info.month = monthText(m_month);
    }

    m_info.eTag = QString::fromLatin1(downloader()->replyHeader("ETag"));
    m_info.lastModified = QString::fromLatin1(downloader()->replyHeader("Last-Modified"));

    startStore(data);
}

bool TaskCountryDownloader::writeTable(const QByteArray &table) const
{
    const QString tempFilePath = m_tableFilePath + ".tmp";

    if (FileUtil::writeFileData(tempFilePath, table)
            && FileUtil::renameFile(tempFilePath, m_tableFilePath))
        return true;

    FileUtil::removeFile(tempFilePath);

    return false;
}

void TaskCountryDownloader::finishError(CountryDbError::ErrorCode code, int statusCode)
{
    m_error.code = code;
    m_error.statusCode = statusCode;

    finish();
}
