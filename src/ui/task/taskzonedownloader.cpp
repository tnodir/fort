#include "taskzonedownloader.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>

#include <util/conf/confbuffer.h>
#include <util/fileutil.h>
#include <util/json/jsonfilter.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/netdownloader.h>
#include <util/stringutil.h>

namespace {
const QLoggingCategory LC("task.zoneDownloader");

// The driver gets the Hosts Zone's addresses at runtime
QByteArray emptyZoneData()
{
    ConfBuffer confBuf;
    confBuf.writeZone(IpRange());

    return confBuf.buffer();
}

bool isCommentLine(const QStringView line)
{
    return line.startsWith('#') || line.startsWith(';');
}

// No lines but the commented ones
bool isTextEmpty(const QString &text)
{
    const auto lines = StringUtil::splitView(text, QLatin1Char('\n'), /*skipEmptyParts=*/true);

    return std::all_of(lines.begin(), lines.end(), [](const QStringView line) {
        const auto lineTrimmed = line.trimmed();

        return lineTrimmed.isEmpty() || isCommentLine(lineTrimmed);
    });
}

template<typename Lines>
StringViewList parseLines(const QRegularExpression &re, const Lines &lines)
{
    StringViewList list;

    for (const QStringView line : lines) {
        if (isCommentLine(line))
            continue;

        // A pattern may match several addresses of a line, e.g. the hosts file's aliases
        auto it = StringUtil::globalMatch(re, line);
        while (it.hasNext()) {
            const auto match = it.next();

            list.append(line.mid(match.capturedStart(1), match.capturedLength(1)));
        }
    }

    return list;
}

QString listChecksum(const StringViewList &list)
{
    QCryptographicHash cryptoHash(QCryptographicHash::Sha256);

    for (const QStringView ip : list) {
        cryptoHash.addData(ip.toLatin1());
        cryptoHash.addData("\n");
    }

    return QString::fromLatin1(cryptoHash.result().toHex());
}
}

TaskZoneDownloader::TaskZoneDownloader(QObject *parent) : TaskDownloader(parent)
{
    setDownloadMaxTryCount(3);
}

bool TaskZoneDownloader::setupDownloader()
{
    TaskDownloader::setupDownloader();

    m_changed = false;

    // Load addresses from text inline
    if (url().isEmpty()) {
        loadTextInline();
        return false;
    }

    // Load addresses from local file
    if (isLocalFileUrl(url())) {
        loadLocalFile();
        return false;
    }

    downloader()->setIgnoreSslErrors(true);
    downloader()->setUrl(url());
    downloader()->setData(formData().toUtf8());

    return true;
}

bool TaskZoneDownloader::isLocalUrl(const QString &url)
{
    return url.isEmpty() || isLocalFileUrl(url);
}

void TaskZoneDownloader::downloadFinished(const QByteArray &data, bool success)
{
    if (!success) {
        finish();
        return;
    }

    startStore(data);
}

bool TaskZoneDownloader::storeData(const QByteArray &data)
{
    const bool success = isJson() ? storeJsonData(data) : storeTextData(data);

    if (!success) {
        setSourceModTime({}); // the next run reads the local file again
    }

    return success;
}

bool TaskZoneDownloader::storeFile(const QString &filePath)
{
    const auto fileModTime = FileUtil::fileModTime(filePath);

    if (isFileStored(fileModTime))
        return true;

    setSourceModTime(fileModTime);

    return TaskDownloader::storeFile(filePath);
}

bool TaskZoneDownloader::storeTextData(const QByteArray &data)
{
    const auto text = QString::fromLatin1(data);
    const auto list = parseAddresses(text);

    return storeChangedList(
            list, [&] { return isHosts() ? storeHosts(list) : storeAddresses(list); });
}

bool TaskZoneDownloader::storeChangedList(
        const StringViewList &list, const std::function<bool()> &store)
{
    m_changed = false;

    if (list.isEmpty() && !isTextInlineEmpty())
        return false;

    const auto newChecksum = listChecksum(list);
    const bool isSameList = textChecksum() == newChecksum && addressCount() == list.size();
    if (isSameList && isCacheValid())
        return true;

    m_changed = store();

    if (m_changed) {
        setTextChecksum(newChecksum);
        setAddressCount(list.size());
    } else {
        handleStoreFailed();
    }

    return m_changed;
}

void TaskZoneDownloader::handleStoreFailed()
{
    setTextChecksum({}); // the next run stores the same list again

    if (!isCacheValid()) {
        setAddressCount(0);
    }
}

bool TaskZoneDownloader::isTextInlineEmpty() const
{
    return url().isEmpty() && isTextEmpty(textInline());
}

bool TaskZoneDownloader::isFileStored(const QDateTime &fileModTime) const
{
    return fileModTime.isValid() && sourceModTime() == fileModTime && isListStored();
}

bool TaskZoneDownloader::isListStored() const
{
    return addressCount() > 0 && isCacheValid();
}

bool TaskZoneDownloader::hasCache() const
{
    return FileUtil::fileExists(cacheFileBinPath());
}

bool TaskZoneDownloader::isCacheValid() const
{
    QByteArray binData;

    return readCacheBinData(cacheFileBinPath(), binChecksum(), binData);
}

void TaskZoneDownloader::loadTextInline()
{
    const QByteArray data = textInline().toUtf8();

    downloadFinished(data, /*success=*/true);
}

void TaskZoneDownloader::loadLocalFile()
{
    startStoreFile(url());
}

bool TaskZoneDownloader::parseJsonStrings(const QByteArray &data, QStringList &strings) const
{
    JsonFilter filter;
    if (!filter.parse(jsonFilter())) {
        qCWarning(LC) << zoneName() << ": Bad JSON filter:" << jsonFilter();
        return false;
    }

    QJsonParseError jsonError;
    const auto doc = QJsonDocument::fromJson(data, &jsonError);
    if (doc.isNull()) {
        qCWarning(LC) << zoneName() << ":" << jsonError.errorString();
        return false;
    }

    strings = filter.select(doc);

    return true;
}

StringViewList TaskZoneDownloader::parseAddresses(const QString &text) const
{
    const auto lines = StringUtil::tokenizeView(text, QLatin1Char('\n'), true);

    return parseLines(QRegularExpression(pattern()), lines);
}

bool TaskZoneDownloader::storeJsonData(const QByteArray &data)
{
    QStringList strings;
    if (!parseJsonStrings(data, strings))
        return false;

    // Each string is a line: a string not of an address is skipped
    const auto lines = parseLines(QRegularExpression(pattern()), strings);

    IpRange ipRange;
    ipRange.setEmptyNetMask(emptyNetMask());

    const auto list = ipRange.fromValidList(lines, sort());

    return storeChangedList(list, [&] { return storeIpRange(ipRange); });
}

bool TaskZoneDownloader::storeAddresses(const StringViewList &list)
{
    IpRange ipRange;
    ipRange.setEmptyNetMask(emptyNetMask());

    if (!ipRange.fromList(list, sort())) {
        qCWarning(LC) << zoneName() << ":" << ipRange.errorLineAndMessageDetails();
        return false;
    }

    return storeIpRange(ipRange);
}

bool TaskZoneDownloader::storeIpRange(const IpRange &ipRange)
{
    ConfBuffer confBuf;
    confBuf.writeZone(ipRange);

    m_zoneData = confBuf.buffer();

    return storeCacheData(m_zoneData);
}

bool TaskZoneDownloader::storeHosts(const StringViewList &list)
{
    HostRange hostRange;

    if (!hostRange.fromList(list)) {
        qCWarning(LC) << zoneName() << ":" << hostRange.errorLineAndMessageDetails();
        return false;
    }

    m_zoneData = emptyZoneData();

    return storeCacheData(hostRange.toText().toUtf8());
}

bool TaskZoneDownloader::loadAddresses()
{
    if (!isHosts()) {
        return loadCacheData(m_zoneData);
    }

    if (!hasCache())
        return false;

    m_zoneData = emptyZoneData();

    return true;
}

bool TaskZoneDownloader::loadHosts(const QString &cacheFilePath, const QString &binChecksum,
        bool subdomains, HostRange &hostRange)
{
    QByteArray data;
    if (!readCacheFile(cacheFilePath, binChecksum, data))
        return false;

    hostRange.setWithSubdomains(subdomains);

    return hostRange.fromText(QString::fromUtf8(data));
}

bool TaskZoneDownloader::loadAddressesText(QString &text) const
{
    QByteArray data;

    return readCacheFile(cacheFileBinPath(), binChecksum(), data) && cacheDataToText(data, text);
}

bool TaskZoneDownloader::saveAddressesAsText(const QString &filePath) const
{
    QString text;

    return loadAddressesText(text) && FileUtil::writeFile(filePath, text);
}

bool TaskZoneDownloader::storeCacheData(const QByteArray &data)
{
    FileUtil::removeFile(cacheFileBinPath());

    if (data.isEmpty())
        return false;

    const auto binData = qCompress(data);

    setBinChecksum(StringUtil::cryptoChecksum(binData));

    return FileUtil::writeFileData(cacheFileBinPath(), binData);
}

bool TaskZoneDownloader::loadCacheData(QByteArray &data)
{
    if (!hasCache())
        return false;

    if (!readCacheFile(cacheFileBinPath(), binChecksum(), data)) {
        FileUtil::removeFile(cacheFileBinPath());
        return false;
    }

    return true;
}

bool TaskZoneDownloader::readCacheBinData(
        const QString &filePath, const QString &binChecksum, QByteArray &binData)
{
    binData = FileUtil::readFileData(filePath);

    return binChecksum == StringUtil::cryptoChecksum(binData);
}

bool TaskZoneDownloader::readCacheFile(
        const QString &filePath, const QString &binChecksum, QByteArray &data)
{
    QByteArray binData;
    if (!readCacheBinData(filePath, binChecksum, binData))
        return false;

    data = qUncompress(binData);

    return true;
}

bool TaskZoneDownloader::cacheDataToText(const QByteArray &data, QString &text) const
{
    if (isHosts()) {
        text = QString::fromUtf8(data);
        return true;
    }

    ConfBuffer confBuf(data);

    IpRange ipRange;
    if (!confBuf.loadZone(ipRange))
        return false;

    text = ipRange.toText();

    return true;
}

QString TaskZoneDownloader::cacheFileBasePath() const
{
    return cachePath() + QString::number(zoneId());
}

QString TaskZoneDownloader::cacheFileBinPath() const
{
    return cacheFileBasePath() + ".bin";
}
