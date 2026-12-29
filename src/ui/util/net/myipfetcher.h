#ifndef MYIPFETCHER_H
#define MYIPFETCHER_H

#include <QElapsedTimer>
#include <QObject>

#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "netaddresswatcher.h"

class NetDownloader;

struct MyIpInfo
{
    quint16 country = 0;

    QString countryName;
    QString city;
    QString ip;
    QString errorText;

    // The unknown country has its own flag
    QString flagIconPath() const;

    // The location and the address by lines, or the error
    QString text() const;
};

// The public IP address and its location by ip-api.com: requested only while someone shows it,
// by calling fetchIfExpired()
class MyIpFetcher : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit MyIpFetcher(QObject *parent = nullptr);

    const MyIpInfo &info() const { return m_info; }

    void setUp() override;

    // Does nothing while the session is locked
    void fetchIfExpired();

signals:
    // Also on the info's reset by the addresses' change
    void fetched();

private slots:
    void onDownloaded(const QByteArray &data, bool success);

private:
    void setupAddressWatcher();
    void setupSessionLock();

    void onAddressesChanged();

    bool isExpired() const;

    void startDownloader();
    void closeDownloader();

    // By the reply; the last allowed one has the address too
    bool isLimitReached() const;
    void setupPause();
    void logError(const QString &errorString);

private:
    bool m_sessionLocked = false;

    qint64 m_pauseMsec = 0; // since the request's start, by the site's limit

    NetDownloader *m_downloader = nullptr;

    QElapsedTimer m_requestTimer;
    TriggerTimer m_addressesChangedTimer;

    NetAddressWatcher m_addressWatcher;

    QString m_loggedError;

    MyIpInfo m_info;
};

#endif // MYIPFETCHER_H
