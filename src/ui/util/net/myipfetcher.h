#ifndef MYIPFETCHER_H
#define MYIPFETCHER_H

#include <QElapsedTimer>
#include <QObject>

class NetDownloader;

struct MyIpInfo
{
    quint16 country = 0;

    QString countryName;
    QString city;
    QString ip;
    QString errorText;
};

// The public IP address and its location by ip-api.com
class MyIpFetcher : public QObject
{
    Q_OBJECT

public:
    explicit MyIpFetcher(QObject *parent = nullptr);

    const MyIpInfo &info() const { return m_info; }

    void fetchIfExpired();

signals:
    void fetched();

private slots:
    void onDownloaded(const QByteArray &data, bool success);

private:
    NetDownloader *m_downloader = nullptr;

    QElapsedTimer m_fetchedTimer;

    MyIpInfo m_info;
};

#endif // MYIPFETCHER_H
