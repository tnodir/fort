#ifndef TASKDOWNLOADER_H
#define TASKDOWNLOADER_H

#include <functional>

#include "taskworker.h"

QT_FORWARD_DECLARE_CLASS(QThread)

class NetDownloader;

class TaskDownloader : public TaskWorker
{
    Q_OBJECT

public:
    explicit TaskDownloader(QObject *parent = nullptr);
    ~TaskDownloader() override;

    NetDownloader *downloader() const { return m_downloader; }

protected:
    void setDownloadMaxTryCount(quint16 v) { m_downloadMaxTryCount = v; }

    static bool isLocalFileUrl(const QString &url);

    // Returns whether to download: else the data is loaded without the downloader
    virtual bool setupDownloader();

    // Runs storeData() by a thread: the task is finished with its result
    void startStore(const QByteArray &data);

    // Runs storeFile() by a thread
    void startStoreFile(const QString &filePath);

    // Called by the store's thread
    virtual bool storeData(const QByteArray &data);

    // Called by the store's thread: reads the file for storeData()
    virtual bool storeFile(const QString &filePath);

public slots:
    void run() override;
    void finish(bool success = false) override;

protected slots:
    virtual void downloadFinished(const QByteArray &data, bool success) = 0;

    void startDownloader();

private:
    void onFinished(const QByteArray &data, bool success);

    void startStoreThread(const std::function<bool()> &store);

    void createDownloader();
    void deleteDownloader();

    void waitStore();

private:
    bool m_stored = false; // written by the store's thread

    quint16 m_downloadMaxTryCount = 0;
    quint16 m_downloadTryCount = 0;

    NetDownloader *m_downloader = nullptr;

    QThread *m_storeThread = nullptr;
};

#endif // TASKDOWNLOADER_H
