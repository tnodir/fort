#include "myipfetcher.h"

#include <util/json/jsonutil.h>

#include "countryrange.h"
#include "netdownloader.h"

namespace {

// The free ip-api.com allows 45 requests per minute and only by HTTP
inline constexpr char myIpUrl[] =
        "http://ip-api.com/json/?fields=status,message,country,countryCode,city,query";

inline constexpr qint64 fetchExpireMsec = 60 * 1000;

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

MyIpFetcher::MyIpFetcher(QObject *parent) : QObject(parent) { }

void MyIpFetcher::fetchIfExpired()
{
    if (m_downloader)
        return;

    if (m_fetchedTimer.isValid() && !m_fetchedTimer.hasExpired(fetchExpireMsec))
        return;

    m_downloader = new NetDownloader(this);
    m_downloader->setUrl(myIpUrl);

    connect(m_downloader, &NetDownloader::finished, this, &MyIpFetcher::onDownloaded);

    m_downloader->start();
}

void MyIpFetcher::onDownloaded(const QByteArray &data, bool success)
{
    m_downloader->deleteLater();
    m_downloader = nullptr;

    m_fetchedTimer.start();

    m_info = success ? parseReply(data) : MyIpInfo {};

    if (m_info.ip.isEmpty() && m_info.errorText.isEmpty()) {
        m_info.errorText = tr("Request failed");
    }

    emit fetched();
}
