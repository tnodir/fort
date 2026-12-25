#pragma once

#include <QEventLoop>
#include <QSignalSpy>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>

#include <googletest.h>
#include <httpserver.h>

#include <util/fileutil.h>
#include <util/net/netdownloader.h>

class NetDownloaderTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void NetDownloaderTest::SetUp() { }

void NetDownloaderTest::TearDown() { }

namespace {

// A TLS server of a self-signed certificate
QTcpServer *createTlsServer()
{
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setLocalCertificate(
            QSslCertificate(FileUtil::readFileData(":/data/tls/cert.pem"), QSsl::Pem));
    conf.setPrivateKey(QSslKey(FileUtil::readFileData(":/data/tls/key.pem"), QSsl::Rsa));
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);

    auto server = new QSslServer();
    server->setSslConfiguration(conf);

    return server;
}

class DownloadServer : public HttpServer
{
public:
    using HttpServer::HttpServer;

    QString url(const char *scheme, const char *path = "/") const
    {
        return QString("%1://127.0.0.1:%2%3").arg(scheme, QString::number(port()), path);
    }

public:
    HttpResponse response;

protected:
    HttpResponse createResponse(const HttpRequest &request) override
    {
        if (request.header.startsWith("get /redirect ")) {
            return { .status = 302, .headerLines = "Location: /target\r\n", .body = "moved" };
        }

        return response;
    }
};

struct DownloadOptions
{
    bool ignoreSslErrors = false;
    bool followRedirects = true;
};

struct DownloadResult
{
    bool success = false;
    int statusCode = 0;
    QString errorString;
    QByteArray data;
};

DownloadResult download(const QString &url, const DownloadOptions &options = {})
{
    NetDownloader downloader;
    downloader.setIgnoreSslErrors(options.ignoreSslErrors);
    downloader.setFollowRedirects(options.followRedirects);
    downloader.setUrl(url);
    downloader.setRequestHeaders({ { "x-apikey", "secret" } });

    DownloadResult result;
    QEventLoop loop;
    QObject::connect(&downloader, &NetDownloader::finished, &loop,
            [&](const QByteArray &data, bool success) {
                result = { success, downloader.statusCode(), downloader.errorString(), data };
                loop.quit();
            });

    downloader.start();
    loop.exec();

    return result;
}

}

TEST_F(NetDownloaderTest, errorReplyBody)
{
    const QByteArray json = R"({"error": {"code": "NotFoundError", "message": "Not found"}})";

    DownloadServer server;

    const QList<HttpResponse> responses = {
        { .status = 404, .body = json },
        { .status = 404,
                .headerLines = "Content-Encoding: deflate\r\n",
                .body = qCompress(json).mid(4) }, // without the size added by Qt
        { .status = 401, .body = json },
        { .status = 429, .body = json },
    };

    for (const HttpResponse &response : responses) {
        server.response = response;

        for (const bool followRedirects : { false, true }) {
            const DownloadResult result =
                    download(server.url("http"), { .followRedirects = followRedirects });

            ASSERT_FALSE(result.success);
            ASSERT_EQ(result.statusCode, response.status);
            ASSERT_EQ(result.data, json);
        }
    }
}

TEST_F(NetDownloaderTest, followRedirects)
{
    DownloadServer server;
    server.response = { .body = "target" };

    // The redirect is followed with the request's headers
    {
        const DownloadResult result = download(server.url("http", "/redirect"));

        ASSERT_TRUE(result.success);
        ASSERT_EQ(result.statusCode, 200);
        ASSERT_EQ(result.data, "target");

        ASSERT_EQ(server.requests.size(), 2);
        ASSERT_TRUE(server.requests.at(1).header.startsWith("get /target "));
        ASSERT_TRUE(server.requests.at(1).header.contains("x-apikey: secret\r\n"));
    }

    server.requests.clear();

    {
        const DownloadResult result =
                download(server.url("http", "/redirect"), { .followRedirects = false });

        ASSERT_FALSE(result.success);
        ASSERT_EQ(result.statusCode, 302);

        ASSERT_EQ(server.requests.size(), 1);
    }

    // Not a redirect
    {
        const DownloadResult result =
                download(server.url("http", "/target"), { .followRedirects = false });

        ASSERT_TRUE(result.success);
        ASSERT_EQ(result.statusCode, 200);
        ASSERT_EQ(result.data, "target");
    }
}

TEST_F(NetDownloaderTest, errorString)
{
    DownloadServer server;
    server.response = { .body = "target" };

    NetDownloader downloader;
    QSignalSpy finished(&downloader, &NetDownloader::finished);

    // No code comes without the server's reply
    server.isAborting = true;
    downloader.setUrl(server.url("http"));
    downloader.start();
    ASSERT_TRUE(finished.wait());
    ASSERT_EQ(downloader.statusCode(), 0);
    ASSERT_FALSE(downloader.errorString().isEmpty());

    // The former text isn't kept
    server.isAborting = false;
    downloader.start();
    ASSERT_TRUE(finished.wait());
    ASSERT_EQ(downloader.statusCode(), 200);
    ASSERT_TRUE(downloader.errorString().isEmpty());
}

TEST_F(NetDownloaderTest, ignoreSslErrors)
{
    DownloadServer server(createTlsServer());
    server.response = { .body = "target" };

    // The certificate's error is ignored
    {
        const DownloadResult result =
                download(server.url("https"), { .ignoreSslErrors = true });

        ASSERT_TRUE(result.success);
        ASSERT_EQ(result.statusCode, 200);
        ASSERT_EQ(result.data, "target");

        ASSERT_EQ(server.requests.size(), 1);
    }

    server.requests.clear();

    // The request isn't sent
    {
        const DownloadResult result = download(server.url("https"));

        ASSERT_FALSE(result.success);
        ASSERT_EQ(result.statusCode, 0);
        ASSERT_FALSE(result.errorString.isEmpty());
        ASSERT_TRUE(result.data.isEmpty());

        ASSERT_TRUE(server.requests.isEmpty());
    }
}
