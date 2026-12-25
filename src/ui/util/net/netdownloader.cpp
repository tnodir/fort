#include "netdownloader.h"

#include <QLoggingCategory>
#include <QNetworkAccessManager>

namespace {

const QLoggingCategory LC("util.net.downloader");

inline constexpr int DownloadIdleTimeout = 60 * 1000; // 1 minute
inline constexpr int DownloadMaxSize = 32 * 1024 * 1024;

int replyStatusCode(const QNetworkReply *reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

}

NetDownloader::NetDownloader(QObject *parent) :
    QObject(parent), m_manager(new QNetworkAccessManager(this))
{
    m_idleTimer.setInterval(DownloadIdleTimeout);

    connect(&m_idleTimer, &QTimer::timeout, this, [&] {
        qCDebug(LC) << "Error: Download idle timed out";

        m_errorString = "Idle timed out";
        finish();
    });
}

void NetDownloader::setStarted(bool v)
{
    if (m_started != v) {
        m_started = v;
        emit startedChanged(v);
    }
}

QByteArray NetDownloader::replyHeader(const QByteArray &name) const
{
    for (const auto &[headerName, value] : m_replyHeaders) {
        if (headerName.compare(name, Qt::CaseInsensitive) == 0)
            return value;
    }

    return {};
}

QByteArray NetDownloader::takeBuffer()
{
    QByteArray buf;
    m_buffer.swap(buf);
    return buf;
}

void NetDownloader::start()
{
    qCDebug(LC) << "Fetch:" << url() << data();

    setStarted(true);
    setAborted(false);

    m_statusCode = 0;
    m_replyHeaders.clear();
    m_errorString.clear();
    m_buffer.clear();

    m_idleTimer.start();

    QNetworkRequest request(url());
    setupRequest(request);

    if (!m_data.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        m_reply = m_manager->post(request, data());
    } else {
        m_reply = m_manager->get(request);
    }

    connect(m_reply, &QNetworkReply::downloadProgress, this, &NetDownloader::onDownloadProgress);
    connect(m_reply, &QNetworkReply::finished, this, &NetDownloader::onFinished);
    connect(m_reply, &QNetworkReply::errorOccurred, this, &NetDownloader::onErrorOccurred);
    connect(m_reply, &QNetworkReply::sslErrors, this, &NetDownloader::onSslErrors);
}

void NetDownloader::finish(bool success)
{
    if (!started() || aborted())
        return;

    setStarted(false);
    setAborted(true);

    m_idleTimer.stop();

    if (m_reply) {
        readReplyStatus();

        m_reply->abort();
        m_reply->close();

        m_reply->deleteLater();
        m_reply = nullptr;
    }

    emit finished(takeBuffer(), success);
}

void NetDownloader::setupRequest(QNetworkRequest &request) const
{
    for (const auto &[name, value] : m_requestHeaders) {
        request.setRawHeader(name, value);
    }

    if (!followRedirects()) {
        request.setAttribute(
                QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    }
}

void NetDownloader::readReplyStatus()
{
    m_statusCode = replyStatusCode(m_reply);
    m_replyHeaders = m_reply->rawHeaderPairs();
}

void NetDownloader::onDownloadProgress(qint64 bytesReceived, qint64 /*bytesTotal*/)
{
    if (m_aborted)
        return;

    m_idleTimer.start();

    if (bytesReceived == 0)
        return;

    const QByteArray data = m_reply->read(DownloadMaxSize - m_buffer.size());

    m_buffer.append(data);

    const int bufferSize = m_buffer.size();
    if (bufferSize < DownloadMaxSize) {
        emit dataReceived(bufferSize);
    } else {
        qCWarning(LC) << "Error: Too big file";

        m_errorString = "Too big file";
        finish();
    }
}

void NetDownloader::onFinished()
{
    // A redirect that isn't followed has no error
    bool success = (m_reply->error() == QNetworkReply::NoError && replyStatusCode(m_reply) < 300);

    if (success && m_buffer.isEmpty()) {
        m_errorString = "Empty reply";
        success = false;
    }

    finish(success);
}

void NetDownloader::onErrorOccurred(QNetworkReply::NetworkError error)
{
    if (m_aborted)
        return;

    // The finished() signal follows: aborting the reply here would set its error again
    if (logErrors()) {
        qCWarning(LC) << "Error:" << error << m_reply->errorString();
    }

    // The SSL error is set already: the reply's text may not have its details
    if (m_errorString.isEmpty()) {
        m_errorString = m_reply->errorString();
    }
}

void NetDownloader::onSslErrors(const QList<QSslError> &errors)
{
    if (m_aborted)
        return;

    for (const QSslError &error : errors) {
        qCWarning(LC) << "SSL Error:" << error.errorString();
    }

    if (ignoreSslErrors()) {
        m_reply->ignoreSslErrors();
    } else if (!errors.isEmpty()) {
        m_errorString = "SSL Error: " + errors.first().errorString();
    }
}
