#ifndef DNSHTTPSRESOLVER_H
#define DNSHTTPSRESOLVER_H

#include <QNetworkAccessManager>

#include "dnshttpsbaseresolver.h"

QT_FORWARD_DECLARE_CLASS(QNetworkReply)

// Sends the queries to the DNS over HTTPS servers by QNetworkAccessManager: HTTP/2 or HTTP/1.1
class DnsHttpsResolver : public DnsHttpsBaseResolver
{
    Q_OBJECT

public:
    explicit DnsHttpsResolver(QObject *parent = nullptr);

protected:
    void sendServerQuery(const DnsServersQueryPtr &query, int serverIndex) override;

private:
    void processReply(const DnsServersQueryPtr &query, int serverIndex, QNetworkReply *reply);

private:
    QNetworkAccessManager m_manager;
};

#endif // DNSHTTPSRESOLVER_H
