#include "taskdownloader.h"

#include <QUrl>

#include <util/net/netdownloader.h>

namespace {

// A redirect or a client error is the server's final answer: a retry doesn't change it
bool isFinalReply(int statusCode)
{
    return statusCode >= 300 && statusCode < 500;
}

}

TaskDownloader::TaskDownloader(QObject *parent) : TaskWorker(parent) { }

bool TaskDownloader::isLocalFileUrl(const QString &url)
{
    return QUrl::fromUserInput(url).isLocalFile();
}

bool TaskDownloader::setupDownloader()
{
    m_downloadTryCount = 0;

    return true;
}

void TaskDownloader::run()
{
    createDownloader();

    if (setupDownloader()) {
        startDownloader();
    }
}

void TaskDownloader::finish(bool success)
{
    if (!m_downloader)
        return;

    deleteDownloader();

    emit finished(success);
}

void TaskDownloader::createDownloader()
{
    if (m_downloader)
        return;

    m_downloader = new NetDownloader(this);

    connect(m_downloader, &NetDownloader::finished, this, &TaskDownloader::onFinished);
}

void TaskDownloader::deleteDownloader()
{
    if (!m_downloader)
        return;

    m_downloader->disconnect(this); // to avoid recursive call on abort()

    m_downloader->finish();

    m_downloader->deleteLater();
    m_downloader = nullptr;
}

void TaskDownloader::startDownloader()
{
    if (m_downloader) {
        m_downloader->start();
    }
}

void TaskDownloader::onFinished(const QByteArray &data, bool success)
{
    if (!success && !isFinalReply(m_downloader->statusCode())) {
        if (++m_downloadTryCount < m_downloadMaxTryCount) {
            startDownloader();
            return;
        }
    }

    emit downloadFinished(data, success);
}
