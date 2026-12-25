#ifndef NETDOWNLOADER_H
#define NETDOWNLOADER_H

#include <QNetworkReply>
#include <QObject>
#include <QTimer>

QT_FORWARD_DECLARE_CLASS(QNetworkAccessManager)
QT_FORWARD_DECLARE_CLASS(QNetworkReply)

class NetDownloader : public QObject
{
    Q_OBJECT

public:
    explicit NetDownloader(QObject *parent = nullptr);

    bool started() const { return m_started; }
    void setStarted(bool v);

    bool aborted() const { return m_aborted; }
    void setAborted(bool v) { m_aborted = v; }

    // For a user's own URL only: its server may have a self-signed certificate
    bool ignoreSslErrors() const { return m_ignoreSslErrors; }
    void setIgnoreSslErrors(bool v) { m_ignoreSslErrors = v; }

    // Off: the caller logs the errorString() itself
    bool logErrors() const { return m_logErrors; }
    void setLogErrors(bool v) { m_logErrors = v; }

    // The download is failed after such time without a received data
    void setIdleTimeout(int msecs) { m_idleTimer.setInterval(msecs); }

    // Not for the requests with a secret: a redirect is followed with the request's headers
    bool followRedirects() const { return m_followRedirects; }
    void setFollowRedirects(bool v) { m_followRedirects = v; }

    QString url() const { return m_url; }
    void setUrl(const QString &url) { m_url = url; }

    QByteArray data() const { return m_data; }
    void setData(const QByteArray &data) { m_data = data; }

    QList<QNetworkReply::RawHeaderPair> requestHeaders() const { return m_requestHeaders; }
    void setRequestHeaders(const QList<QNetworkReply::RawHeaderPair> &v) { m_requestHeaders = v; }

    int statusCode() const { return m_statusCode; }

    QList<QNetworkReply::RawHeaderPair> replyHeaders() const { return m_replyHeaders; }
    QByteArray replyHeader(const QByteArray &name) const;

    QString errorString() const { return m_errorString; }

    QByteArray buffer() const { return m_buffer; }
    void setBuffer(const QByteArray &buffer) { m_buffer = buffer; }

    QByteArray takeBuffer();

signals:
    void startedChanged(bool started);
    void dataReceived(int size);
    void finished(const QByteArray &data, bool success);

public slots:
    void start();
    void finish(bool success = false);

private slots:
    void onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal);
    void onFinished();
    void onErrorOccurred(QNetworkReply::NetworkError error);
    void onSslErrors(const QList<QSslError> &errors);

private:
    void setupRequest(QNetworkRequest &request) const;

    void readReplyStatus();

private:
    bool m_started : 1 = false;
    bool m_aborted : 1 = false;
    bool m_ignoreSslErrors : 1 = false;
    bool m_logErrors : 1 = true;
    bool m_followRedirects : 1 = true;

    int m_statusCode = 0;

    QString m_url;
    QByteArray m_data;

    QList<QNetworkReply::RawHeaderPair> m_requestHeaders;
    QList<QNetworkReply::RawHeaderPair> m_replyHeaders;

    QString m_errorString;

    QByteArray m_buffer;

    QTimer m_idleTimer;

    QNetworkAccessManager *m_manager = nullptr;
    QNetworkReply *m_reply = nullptr;
};

#endif // NETDOWNLOADER_H
