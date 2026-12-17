#include "dnshttpsresolver.h"

#include <QNetworkReply>

namespace {

inline constexpr char dnsMessageType[] = "application/dns-message";

QNetworkRequest createRequest(const DnsHttpsServer &server)
{
    QNetworkRequest request(server.url());

    // The certificate is verified by the host name, but the HTTP host is the URL's address:
    // Qt takes HTTP/2's :authority only from the URL, and some servers refuse HTTP/1.1
    request.setPeerVerifyName(server.verifyName());
    request.setHeader(QNetworkRequest::ContentTypeHeader, dnsMessageType);
    request.setRawHeader("Accept", dnsMessageType);
    request.setTransferTimeout(DnsServersResolver::requestTimeout);

    // A redirect's host name would be resolved by the system's resolver, i.e. by the forwarder
    request.setAttribute(
            QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    // The server doesn't track the client by cookies
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);

    return request;
}

}

DnsHttpsResolver::DnsHttpsResolver(QObject *parent) : DnsHttpsBaseResolver(parent) { }

void DnsHttpsResolver::sendServerQuery(const DnsServersQueryPtr &query, int serverIndex)
{
    QNetworkReply *reply = m_manager.post(createRequest(servers().at(serverIndex)), query->data);

    connect(reply, &QNetworkReply::finished, this,
            [=, this] { processReply(query, serverIndex, reply); });
}

void DnsHttpsResolver::processReply(
        const DnsServersQueryPtr &query, int serverIndex, QNetworkReply *reply)
{
    reply->deleteLater();

    if (reply->error() == QNetworkReply::NoError) {
        processResponse(query, serverIndex, reply->readAll());
    } else {
        processError(query, serverIndex, reply->errorString());
    }
}
