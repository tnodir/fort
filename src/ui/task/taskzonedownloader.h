#ifndef TASKZONEDOWNLOADER_H
#define TASKZONEDOWNLOADER_H

#include <QDateTime>

#include <functional>

#include <util/util_types.h>

#include "taskdownloader.h"

class HostRange;
class IpRange;

class TaskZoneDownloader : public TaskDownloader
{
    Q_OBJECT

public:
    explicit TaskZoneDownloader(QObject *parent = nullptr);

    bool zoneEnabled() const { return m_zoneEnabled; }
    void setZoneEnabled(bool v) { m_zoneEnabled = v; }

    bool sort() const { return m_sort; }
    void setSort(bool v) { m_sort = v; }

    bool isHosts() const { return m_isHosts; }
    void setIsHosts(bool v) { m_isHosts = v; }

    bool isJson() const { return m_isJson; }
    void setIsJson(bool v) { m_isJson = v; }

    bool hostSubdomains() const { return m_hostSubdomains; }
    void setHostSubdomains(bool v) { m_hostSubdomains = v; }

    int emptyNetMask() const { return m_emptyNetMask; }
    void setEmptyNetMask(int v) { m_emptyNetMask = v; }

    int zoneId() const { return m_zoneId; }
    void setZoneId(int v) { m_zoneId = v; }

    int addressCount() const { return m_addressCount; }
    void setAddressCount(int v) { m_addressCount = v; }

    QString zoneName() const { return m_zoneName; }
    void setZoneName(const QString &v) { m_zoneName = v; }

    QString url() const { return m_url; }
    void setUrl(const QString &v) { m_url = v; }

    QString formData() const { return m_formData; }
    void setFormData(const QString &v) { m_formData = v; }

    QString jsonFilter() const { return m_jsonFilter; }
    void setJsonFilter(const QString &v) { m_jsonFilter = v; }

    QString textInline() const { return m_textInline; }
    void setTextInline(const QString &v) { m_textInline = v; }

    QString pattern() const { return m_pattern; }
    void setPattern(const QString &v) { m_pattern = v; }

    QString textChecksum() const { return m_textChecksum; }
    void setTextChecksum(const QString &v) { m_textChecksum = v; }

    QString binChecksum() const { return m_binChecksum; }
    void setBinChecksum(const QString &v) { m_binChecksum = v; }

    QString cachePath() const { return m_cachePath; }
    void setCachePath(const QString &v) { m_cachePath = v; }

    QDateTime sourceModTime() const { return m_sourceModTime; }
    void setSourceModTime(const QDateTime &v) { m_sourceModTime = v; }

    QDateTime lastSuccess() const { return m_lastSuccess; }
    void setLastSuccess(const QDateTime &v) { m_lastSuccess = v; }

    // Whether new addresses are stored: the source's unchanged ones are a success too
    bool changed() const { return m_changed; }

    const QByteArray &zoneData() const { return m_zoneData; }

    // The addresses of the inline text (no URL) or of a local file aren't downloaded
    static bool isLocalUrl(const QString &url);

    // A JSON document's strings selected by the filter
    bool parseJsonStrings(const QByteArray &data, QStringList &strings) const;

    StringViewList parseAddresses(const QString &text) const;

    bool storeJsonData(const QByteArray &data);
    bool storeAddresses(const StringViewList &list);
    bool storeHosts(const StringViewList &list);
    bool loadAddresses();

    // Of a Hosts Zone's cache file of the checksum: called by a worker thread too
    static bool loadHosts(const QString &cacheFilePath, const QString &binChecksum, bool subdomains,
            HostRange &hostRange);

    // The cached addresses: a file of another checksum is an error and is kept
    bool loadAddressesText(QString &text) const;
    bool saveAddressesAsText(const QString &filePath) const;

    QString cacheFileBasePath() const;
    QString cacheFileBinPath() const;

protected:
    bool setupDownloader() override;

    bool storeData(const QByteArray &data) override;

    // The unchanged file isn't read, when its addresses are stored
    bool storeFile(const QString &filePath) override;

protected slots:
    void downloadFinished(const QByteArray &data, bool success) override;

private:
    void loadTextInline();
    void loadLocalFile();

    bool storeTextData(const QByteArray &data);

    // Calls the store function when the cache is outdated
    bool storeChangedList(const StringViewList &list, const std::function<bool()> &store);
    // The previous addresses are kept with their valid cache
    void handleStoreFailed();

    bool storeIpRange(const IpRange &ipRange);

    bool storeCacheData(const QByteArray &data);
    bool loadCacheData(QByteArray &data);

    // The compressed data of the checksum
    static bool readCacheBinData(
            const QString &filePath, const QString &binChecksum, QByteArray &binData);

    // The file of another checksum is kept
    static bool readCacheFile(
            const QString &filePath, const QString &binChecksum, QByteArray &data);

    bool cacheDataToText(const QByteArray &data, QString &text) const;

    // The user's text without addresses is stored, unlike an empty file or response
    bool isTextInlineEmpty() const;

    bool isFileStored(const QDateTime &fileModTime) const;
    // Whether the last list was stored: the older versions kept a failed one's checksum
    // without addresses
    bool isListStored() const;
    bool hasCache() const;
    bool isCacheValid() const;

private:
    bool m_zoneEnabled : 1 = false;
    bool m_sort : 1 = false;
    bool m_isHosts : 1 = false;
    bool m_isJson : 1 = false;
    bool m_hostSubdomains : 1 = false;

    bool m_changed = false; // written by the store's thread

    int m_emptyNetMask = 32;

    int m_zoneId = 0;

    int m_addressCount = 0;

    QString m_zoneName;

    QString m_url;
    QString m_formData;
    QString m_jsonFilter;

    QString m_textInline;

    QString m_pattern;

    QString m_textChecksum;
    QString m_binChecksum;

    QString m_cachePath;

    QDateTime m_sourceModTime;
    QDateTime m_lastSuccess;

    QByteArray m_zoneData;
};

#endif // TASKZONEDOWNLOADER_H
