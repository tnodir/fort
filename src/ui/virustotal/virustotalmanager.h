#ifndef VIRUSTOTALMANAGER_H
#define VIRUSTOTALMANAGER_H

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "virustotalcache.h"
#include "virustotallimiter.h"
#include "virustotalreport.h"

class NetDownloader;

// Asks VirusTotal about the files by the user's API key, a request at a time.
// Only a file's SHA-256 is sent
class VirusTotalManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit VirusTotalManager(const QString &filePath = {}, QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(VirusTotalManager)

    void setUp() override;
    void tearDown() override;

signals:
    void checkFinished(const QString &appPath, const VirusTotalReport &report);

public slots:
    // Each check ends by checkFinished(): at once for a cached report, a longer limit's pause
    // or no API key (StatusNone; also by the Off mode), else after its request: the last asked file
    // is requested first. By the refresh a cached report without a verdict is requested again
    virtual void checkFile(const QString &appPath, bool refresh = false);

protected:
    virtual QString filesUrl() const;
    virtual qint64 currentMsecs() const;

private:
    void setupAppInfoManager();
    void setupConfManager();
    void setupByConfIni();

    void setApiKey(const QString &v);

    // On the first check: without the checks there is no cache's file
    void setupCache();

    void onContentHashFinished(const QString &appPath, const QByteArray &contentHash);
    bool loadCachedReport(
            const QByteArray &contentHash, bool refresh, VirusTotalReport &report) const;

    void enqueueCheck(const QString &appPath, const QByteArray &contentHash);
    void moveToQueueStart(const QByteArray &contentHash);

    void processQueue();
    void startRequest();
    void onRequestFinished(const QByteArray &data);
    VirusTotalReport parseReply(const QByteArray &data) const;

    qint64 retryTime(qint64 now) const;

    bool isRequesting() const;

    void createDownloader();
    void deleteDownloader();

    // The other requests would be answered the same
    static bool isCommonAnswer(const VirusTotalReport &report);

    // Keeps the file's answer in its info too
    void finishCheck(
            const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report);
    void finishChecks(const QList<QByteArray> &contentHashes, const VirusTotalReport &report);
    void finishAllChecks(const VirusTotalReport &report);

private:
    bool m_isCacheSetUp = false; // or failed: it isn't tried again

    NetDownloader *m_downloader = nullptr;

    VirusTotalLimiter m_limiter; // of the API key

    QString m_apiKey;

    VirusTotalCache m_cache;

    QTimer m_waitTimer; // for the limiter

    QHash<QString, bool> m_hashedPaths; // with the refresh, till their SHA-256 is calculated

    QList<QByteArray> m_queue; // the first one is requested, then the last asked ones
    QHash<QByteArray, QStringList> m_queuedPaths; // by the SHA-256
};

#endif // VIRUSTOTALMANAGER_H
