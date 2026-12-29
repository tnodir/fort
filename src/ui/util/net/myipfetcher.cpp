#include "myipfetcher.h"

#include <QLoggingCategory>

#include <common/fortcountry.h>

#include <fortglobal.h>
#include <manager/nativeeventfilter.h>
#include <user/iniuser.h>
#include <util/json/jsonutil.h>

#include "countryrange.h"
#include "netdownloader.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("util.net.myIpFetcher");

// The free ip-api.com allows 45 requests per minute and only by HTTP
inline constexpr char myIpUrl[] =
        "http://ip-api.com/json/?fields=status,message,country,countryCode,city,query";

inline constexpr int requestTimeoutMsec = 10 * 1000;
inline constexpr int addressesChangedDelayMsec = 1000;

// The callers' timers may be early
inline constexpr int expireToleranceMsec = 500;

inline constexpr int httpTooManyRequests = 429;
inline constexpr int limitDefaultSeconds = 60;

MyIpInfo parseReply(const QByteArray &data)
{
    MyIpInfo info;

    QString errorString;
    const QVariantMap map = JsonUtil::jsonToVariant(data, errorString).toMap();

    if (!errorString.isEmpty()) {
        info.errorText = errorString;
        return info;
    }

    if (map.value("status").toString() != "success") {
        info.errorText = map.value("message").toString();
        return info;
    }

    info.country = CountryRange::parseCode(map.value("countryCode").toString().toLatin1());
    info.countryName = map.value("country").toString();
    info.city = map.value("city").toString();
    info.ip = map.value("query").toString();

    return info;
}

}

QString MyIpInfo::flagIconPath() const
{
    return CountryRange::countryIconPath(country != 0 ? country : FORT_COUNTRY_UNKNOWN);
}

QString MyIpInfo::text() const
{
    if (!errorText.isEmpty()) {
        return errorText;
    }

    if (ip.isEmpty())
        return "...";

    QStringList names = { countryName, city };
    names.removeAll(QString());

    if (names.isEmpty()) {
        return ip;
    }

    return names.join(", ") + '\n' + ip;
}

MyIpFetcher::MyIpFetcher(QObject *parent) :
    QObject(parent), m_addressesChangedTimer(addressesChangedDelayMsec)
{
    setupAddressWatcher();
}

void MyIpFetcher::setUp()
{
    setupSessionLock();
}

void MyIpFetcher::fetchIfExpired()
{
    if (m_sessionLocked)
        return;

    if (m_downloader || !isExpired())
        return;

    m_addressWatcher.start();

    startDownloader();
}

void MyIpFetcher::onDownloaded(const QByteArray &data, bool success)
{
    const bool limitReached = isLimitReached();
    if (limitReached) {
        setupPause();
    }

    logError(success ? QString() : m_downloader->errorString());
    closeDownloader();

    m_info = success ? parseReply(data) : MyIpInfo {};

    if (m_info.ip.isEmpty() && m_info.errorText.isEmpty()) {
        m_info.errorText = limitReached ? tr("Request limit reached") : tr("Request failed");
    }

    emit fetched();
}

void MyIpFetcher::setupAddressWatcher()
{
    // A connected VPN changes several addresses: each change restarts the timer
    connect(&m_addressWatcher, &NetAddressWatcher::addressesChanged, &m_addressesChangedTimer,
            qOverload<>(&QTimer::start));
    connect(&m_addressesChangedTimer, &QTimer::timeout, this, &MyIpFetcher::onAddressesChanged);
}

void MyIpFetcher::setupSessionLock()
{
    // The graph is still shown under the lock screen
    auto nativeEventFilter = Fort::dependency<NativeEventFilter>();

    connect(nativeEventFilter, &NativeEventFilter::sessionLocked, this,
            [&] { m_sessionLocked = true; });
    connect(nativeEventFilter, &NativeEventFilter::sessionUnlocked, this,
            [&] { m_sessionLocked = false; });
}

void MyIpFetcher::onAddressesChanged()
{
    const bool wasRequested = (m_downloader != nullptr);

    // The running request may be by the old address
    closeDownloader();

    // The site's limit is by the public IP address: it may be another one now
    m_requestTimer.invalidate();

    // The shown address and country may be the old ones
    m_info = {};
    emit fetched();

    if (wasRequested) {
        fetchIfExpired(); // its caller waits for the reply
    }
}

bool MyIpFetcher::isExpired() const
{
    if (!m_requestTimer.isValid())
        return true;

    const qint64 checkMsec = iniUser().myIpCheckSeconds() * 1000LL - expireToleranceMsec;

    return m_requestTimer.hasExpired(qMax(checkMsec, m_pauseMsec));
}

void MyIpFetcher::startDownloader()
{
    // A new connection for each request: a kept one may still go around the VPN connected later
    m_downloader = new NetDownloader(this);
    m_downloader->setLogErrors(false);
    m_downloader->setIdleTimeout(requestTimeoutMsec);
    m_downloader->setUrl(myIpUrl);

    connect(m_downloader, &NetDownloader::finished, this, &MyIpFetcher::onDownloaded);

    m_pauseMsec = 0;
    m_requestTimer.start();

    m_downloader->start();
}

void MyIpFetcher::closeDownloader()
{
    if (!m_downloader)
        return;

    m_downloader->disconnect(this);
    m_downloader->deleteLater();
    m_downloader = nullptr;
}

bool MyIpFetcher::isLimitReached() const
{
    return m_downloader->statusCode() == httpTooManyRequests
            || m_downloader->replyHeader("X-Rl") == "0";
}

void MyIpFetcher::setupPause()
{
    // The requests over the limit are rejected, then the address is banned for an hour
    bool ok = false;
    const int seconds = m_downloader->replyHeader("X-Ttl").toInt(&ok);

    m_pauseMsec = m_requestTimer.elapsed() + (ok ? seconds : limitDefaultSeconds) * 1000LL;
}

void MyIpFetcher::logError(const QString &errorString)
{
    // Without a network each of the frequent requests fails: don't repeat the same error
    if (m_loggedError == errorString)
        return;

    m_loggedError = errorString;

    if (!errorString.isEmpty()) {
        qCWarning(LC) << "Error:" << errorString;
    }
}
