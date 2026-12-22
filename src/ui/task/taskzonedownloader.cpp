#include "taskzonedownloader.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <util/conf/confbuffer.h>
#include <util/fileutil.h>
#include <util/json/jsonfilter.h>
#include <util/net/hostrange.h>
#include <util/net/iprange.h>
#include <util/net/netdownloader.h>
#include <util/stringutil.h>

namespace {
const QLoggingCategory LC("task.zoneDownloader");

QString binDataChecksum(const QByteArray &binData)
{
    const auto checksumData = QCryptographicHash::hash(binData, QCryptographicHash::Sha256);

    return QString::fromLatin1(checksumData.toHex());
}

// The driver gets the Hosts Zone's addresses at runtime
QByteArray emptyZoneData()
{
    ConfBuffer confBuf;
    confBuf.writeZone(IpRange());

    return confBuf.buffer();
}

template<typename Lines>
StringViewList parseLines(const QRegularExpression &re, const Lines &lines)
{
    StringViewList list;

    for (const QStringView line : lines) {
        if (line.startsWith('#') || line.startsWith(';')) // commented line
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

TaskZoneDownloader::TaskZoneDownloader(QObject *parent) : TaskDownloader(parent) { }

bool TaskZoneDownloader::setupDownloader()
{
    TaskDownloader::setupDownloader();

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
    if (isJson()) {
        return storeJsonData(data);
    }

    const auto text = QString::fromLatin1(data);
    const auto list = parseAddresses(text);

    if (!updateTextChecksum(list))
        return false;

    const bool success = isHosts() ? storeHosts(list) : storeAddresses(list);
    setAddressCount(success ? list.size() : 0);

    return success;
}

bool TaskZoneDownloader::updateTextChecksum(const StringViewList &list)
{
    if (list.isEmpty())
        return false;

    const auto newChecksum = listChecksum(list);
    if (!isCacheOutdated(newChecksum))
        return false;

    setTextChecksum(newChecksum);

    return true;
}

bool TaskZoneDownloader::isCacheOutdated(const QString &newChecksum) const
{
    return textChecksum() != newChecksum || !hasCache();
}

bool TaskZoneDownloader::hasCache() const
{
    return FileUtil::fileExists(cacheFileBinPath());
}

void TaskZoneDownloader::loadTextInline()
{
    const QByteArray data = textInline().toUtf8();

    downloadFinished(data, /*success=*/true);
}

void TaskZoneDownloader::loadLocalFile()
{
    const auto fileModTime = FileUtil::fileModTime(url());

    if (sourceModTime() == fileModTime && hasCache()) {
        finish();
        return;
    }

    setSourceModTime(fileModTime);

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

    if (!updateTextChecksum(list))
        return false;

    const bool success = storeIpRange(ipRange);
    setAddressCount(success ? list.size() : 0);

    return success;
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

    setBinChecksum(binDataChecksum(binData));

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

bool TaskZoneDownloader::readCacheFile(
        const QString &filePath, const QString &binChecksum, QByteArray &data)
{
    const auto binData = FileUtil::readFileData(filePath);

    if (binChecksum != binDataChecksum(binData))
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
