#include "virustotalmanager.h"

#include <QDateTime>

#include <utility>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <fortglobal.h>
#include <util/net/netdownloader.h>

#include "virustotalutil.h"

using namespace Fort;

namespace {

// The minute's limit is waited for, a longer pause is reported
inline constexpr qint64 WAIT_MAX_MSECS = 60 * 1000;

}

VirusTotalManager::VirusTotalManager(const QString &filePath, QObject *parent) :
    QObject(parent), m_cache(filePath)
{
    m_waitTimer.setSingleShot(true);

    connect(&m_waitTimer, &QTimer::timeout, this, &VirusTotalManager::processQueue);
}

void VirusTotalManager::setUp()
{
    setupAppInfoManager();
    setupConfManager();
}

void VirusTotalManager::tearDown()
{
    confManager()->disconnect(this);
    appInfoManager()->disconnect(this);

    m_waitTimer.stop();

    deleteDownloader();
}

QString VirusTotalManager::filesUrl() const
{
    return "https://www.virustotal.com/api/v3/files/";
}

qint64 VirusTotalManager::currentMsecs() const
{
    return QDateTime::currentMSecsSinceEpoch();
}

void VirusTotalManager::setupAppInfoManager()
{
    auto appInfoManager = Fort::dependency<AppInfoManager>();

    connect(appInfoManager, &AppInfoManager::lookupContentHashFinished, this,
            &VirusTotalManager::onContentHashFinished);
}

void VirusTotalManager::setupConfManager()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::iniChanged, this, &VirusTotalManager::setupByConfIni);

    setupByConfIni();
}

void VirusTotalManager::setupByConfIni()
{
    const bool isOff = (ini().virusTotalMode() == IniOptions::VirusTotalOff);

    // Without the key nothing is requested and the waited checks are finished
    setApiKey(isOff ? QString() : ini().virusTotalApiKey());
}

void VirusTotalManager::setApiKey(const QString &v)
{
    if (m_apiKey == v)
        return;

    m_apiKey = v;
    m_limiter = {};

    // The interrupted request is sent again by the new key
    deleteDownloader();

    processQueue();
}

void VirusTotalManager::checkFile(const QString &appPath, bool refresh)
{
    const auto it = m_hashedPaths.find(appPath);
    if (it != m_hashedPaths.end()) {
        it.value() = it.value() || refresh;
        return;
    }

    m_hashedPaths.insert(appPath, refresh);

    appInfoManager()->lookupContentHash(appPath);
}

void VirusTotalManager::setupCache()
{
    if (m_isCacheSetUp)
        return;

    m_isCacheSetUp = true;

    m_cache.setUp();
}

void VirusTotalManager::onContentHashFinished(const QString &appPath, const QByteArray &contentHash)
{
    // It may be looked up by the others
    if (!m_hashedPaths.contains(appPath))
        return;

    const bool refresh = m_hashedPaths.take(appPath);

    if (contentHash.isEmpty()) {
        emit checkFinished(appPath, { .status = VirusTotalReport::StatusFileError });
        return;
    }

    setupCache();

    VirusTotalReport report;
    if (loadCachedReport(contentHash, refresh, report)) {
        finishCheck(appPath, contentHash, report);
        return;
    }

    enqueueCheck(appPath, contentHash);

    processQueue();
}

bool VirusTotalManager::loadCachedReport(
        const QByteArray &contentHash, bool refresh, VirusTotalReport &report) const
{
    // It's being refreshed: the path may be waiting for the new report
    if (m_queuedPaths.contains(contentHash))
        return false;

    if (!m_cache.loadReport(contentHash, currentMsecs() / 1000, report))
        return false;

    const bool canRefresh = !report.isAnalyzed() && !m_apiKey.isEmpty();

    return !(refresh && canRefresh);
}

void VirusTotalManager::enqueueCheck(const QString &appPath, const QByteArray &contentHash)
{
    QStringList &appPaths = m_queuedPaths[contentHash];

    if (!appPaths.contains(appPath)) {
        appPaths.append(appPath);
    }

    moveToQueueStart(contentHash);
}

void VirusTotalManager::moveToQueueStart(const QByteArray &contentHash)
{
    const int startIndex = isRequesting() ? 1 : 0;

    // It's requested already
    if (startIndex != 0 && m_queue.constFirst() == contentHash)
        return;

    m_queue.removeOne(contentHash);
    m_queue.insert(startIndex, contentHash);
}

void VirusTotalManager::processQueue()
{
    if (m_queue.isEmpty() || isRequesting())
        return;

    if (m_apiKey.isEmpty()) {
        finishAllChecks({ .status = VirusTotalReport::StatusNone });
        return;
    }

    const qint64 now = currentMsecs();
    const qint64 waitMsecs = m_limiter.waitMsecs(now);

    if (waitMsecs > WAIT_MAX_MSECS) {
        finishAllChecks(
                { .status = VirusTotalReport::StatusLimitExceeded, .retryTime = retryTime(now) });
    } else if (waitMsecs > 0) {
        m_waitTimer.start(int(waitMsecs));
    } else {
        startRequest();
    }
}

void VirusTotalManager::startRequest()
{
    if (!m_downloader) {
        createDownloader();
    }

    m_limiter.addRequest(currentMsecs());

    m_downloader->setUrl(filesUrl() + QString::fromLatin1(m_queue.constFirst().toHex()));
    m_downloader->setRequestHeaders({ { "x-apikey", m_apiKey.toLatin1() } });
    m_downloader->start();
}

void VirusTotalManager::onRequestFinished(const QByteArray &data)
{
    const qint64 now = currentMsecs();

    VirusTotalReport report = parseReply(data);
    report.checkTime = now / 1000;

    m_limiter.addReply(report.status, now);

    if (report.status == VirusTotalReport::StatusLimitExceeded) {
        report.retryTime = retryTime(now);
    }

    m_cache.saveReport(m_queue.constFirst(), report);

    if (isCommonAnswer(report)) {
        finishAllChecks(report);
    } else {
        finishChecks({ m_queue.takeFirst() }, report);
    }

    processQueue();
}

VirusTotalReport VirusTotalManager::parseReply(const QByteArray &data) const
{
    const int statusCode = m_downloader->statusCode();

    VirusTotalReport report = VirusTotalUtil::parseReply(statusCode, data);

    // An interrupted reply has the successful code
    const bool isInterrupted = (report.status == VirusTotalReport::StatusError && statusCode == 200
            && !m_downloader->errorString().isEmpty());

    if (isInterrupted || report.status == VirusTotalReport::StatusNoAnswer) {
        report.errorText = m_downloader->errorString();
    }

    return report;
}

qint64 VirusTotalManager::retryTime(qint64 now) const
{
    // Rounded up: not before the pause's end
    return (now + m_limiter.waitMsecs(now) + 999) / 1000;
}

bool VirusTotalManager::isRequesting() const
{
    return m_downloader && m_downloader->started();
}

void VirusTotalManager::createDownloader()
{
    m_downloader = new NetDownloader(this);
    m_downloader->setFollowRedirects(false); // the request has the key

    connect(m_downloader, &NetDownloader::finished, this, &VirusTotalManager::onRequestFinished);
}

void VirusTotalManager::deleteDownloader()
{
    if (!m_downloader)
        return;

    m_downloader->disconnect(this); // the interrupted request isn't answered

    m_downloader->finish();

    m_downloader->deleteLater();
    m_downloader = nullptr;
}

bool VirusTotalManager::isCommonAnswer(const VirusTotalReport &report)
{
    return report.status == VirusTotalReport::StatusKeyRejected
            || report.status == VirusTotalReport::StatusNoAnswer;
}

void VirusTotalManager::finishCheck(
        const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report)
{
    appInfoManager()->saveVirusTotalReport(appPath, contentHash, report);

    emit checkFinished(appPath, report);
}

void VirusTotalManager::finishChecks(
        const QList<QByteArray> &contentHashes, const VirusTotalReport &report)
{
    for (const QByteArray &contentHash : contentHashes) {
        const QStringList appPaths = m_queuedPaths.take(contentHash);

        for (const QString &appPath : appPaths) {
            finishCheck(appPath, contentHash, report);
        }
    }
}

void VirusTotalManager::finishAllChecks(const VirusTotalReport &report)
{
    finishChecks(std::exchange(m_queue, {}), report);
}
