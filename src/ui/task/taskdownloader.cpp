#include "taskdownloader.h"

#include <QThread>
#include <QUrl>

#include <util/fileutil.h>
#include <util/net/netdownloader.h>

namespace {

// A redirect or a client error is the server's final answer: a retry doesn't change it
bool isFinalReply(int statusCode)
{
    return statusCode >= 300 && statusCode < 500;
}

}

TaskDownloader::TaskDownloader(QObject *parent) : TaskWorker(parent) { }

TaskDownloader::~TaskDownloader()
{
    if (m_storeThread) {
        waitStore();
    }
}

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

void TaskDownloader::startStore(const QByteArray &data)
{
    startStoreThread([=, this] { return storeData(data); });
}

void TaskDownloader::startStoreFile(const QString &filePath)
{
    startStoreThread([=, this] { return storeFile(filePath); });
}

bool TaskDownloader::storeData(const QByteArray & /*data*/)
{
    return false;
}

bool TaskDownloader::storeFile(const QString &filePath)
{
    return storeData(FileUtil::readFileData(filePath));
}

// A large data is processed for seconds: the service's thread answers the DNS queries meanwhile
void TaskDownloader::startStoreThread(const std::function<bool()> &store)
{
    m_storeThread = QThread::create([=, this] { m_stored = store(); });

    connect(m_storeThread, &QThread::finished, this, [this] { finish(); });

    m_storeThread->start();
}

void TaskDownloader::finish(bool success)
{
    // On abort too: the data may be stored already
    if (m_storeThread) {
        waitStore();
        success = m_stored;
    }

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

void TaskDownloader::waitStore()
{
    m_storeThread->wait();

    delete m_storeThread;
    m_storeThread = nullptr;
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
