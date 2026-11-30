#ifndef TASKCOUNTRYDOWNLOADER_H
#define TASKCOUNTRYDOWNLOADER_H

#include <QDate>
#include <QDateTime>

#include <util/net/countrytablebuilder.h>

#include "taskdownloader.h"

// Of the stored countries' table
struct CountryDbInfo
{
    QString url; // the URL's template the table is of
    QString month; // "YYYY-MM": of a monthly URL
    QString eTag;
    QString lastModified;

    QDateTime sourceModTime; // of a local file
};

struct CountryDbError
{
    enum ErrorCode : qint8 {
        ErrorOk = 0,
        ErrorRead,
        ErrorDownload,
        ErrorTable,
        ErrorWrite,
    };

    ErrorCode code = ErrorOk;
    CountryTableBuilder::ErrorCode tableCode = CountryTableBuilder::ErrorOk;

    int lineNo = 0; // of the table's error
    int statusCode = 0; // of an HTTP reply

    QString text() const;
};

class TaskCountryDownloader : public TaskDownloader
{
    Q_OBJECT

public:
    explicit TaskCountryDownloader(QObject *parent = nullptr);

    // The table is replaced
    bool changed() const { return m_changed; }

    const CountryDbError &error() const { return m_error; }

    const CountryDbInfo &info() const { return m_info; }
    void setInfo(const CountryDbInfo &v) { m_info = v; }

    QString url() const { return m_url; }
    void setUrl(const QString &v) { m_url = v; }

    QString tableFilePath() const { return m_tableFilePath; }
    void setTableFilePath(const QString &v) { m_tableFilePath = v; }

    // Has the "{YYYY}" and "{MM}" placeholders
    static bool isMonthlyUrl(const QString &url);

protected:
    bool setupDownloader() override;

    bool storeData(const QByteArray &data) override;
    bool storeFile(const QString &filePath) override;

protected slots:
    void downloadFinished(const QByteArray &data, bool success) override;

private:
    bool hasTable() const;
    bool isInfoOfUrl() const { return m_info.url == m_url; }

    // The stored info is of the URL
    bool hasTableOfUrl() const;

    void loadLocalFile();
    bool setupMonthlyDownload();
    void setupConditionalDownload();

    void setMonthUrl();

    // Returns whether the failed download is a success without changes or is retried
    bool handleDownloadFailure(int statusCode);

    void startStoreDownloaded(const QByteArray &data);

    bool writeTable(const QByteArray &table) const;

    void finishError(CountryDbError::ErrorCode code, int statusCode = 0);

private:
    bool m_changed = false; // written by the store's thread
    bool m_monthFallback = false;

    CountryDbError m_error;

    QDate m_month; // of a monthly URL's request

    QString m_url;
    QString m_tableFilePath;

    CountryDbInfo m_info;
};

#endif // TASKCOUNTRYDOWNLOADER_H
