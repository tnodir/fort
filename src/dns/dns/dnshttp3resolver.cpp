#include "dnshttp3resolver.h"

#include <QLoggingCategory>
#include <QMutex>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <winhttp.h>

struct DnsHttp3Owner
{
    ~DnsHttp3Owner();

    void closeSession();

    // Queues the request's result to the resolver's thread
    void postResult(DnsServersQueryPtr query, int serverIndex, const QByteArray &response,
            const QString &error);

    DnsHttp3Resolver *resolver = nullptr; // null after the resolver's deletion

    // Closed after the requests: its closing invalidates them, they aren't called back then
    HINTERNET session = nullptr;

    QMutex mutex;
};

DnsHttp3Owner::~DnsHttp3Owner()
{
    closeSession();
}

void DnsHttp3Owner::closeSession()
{
    if (session) {
        WinHttpCloseHandle(session);
        session = nullptr;
    }
}

void DnsHttp3Owner::postResult(
        DnsServersQueryPtr query, int serverIndex, const QByteArray &response, const QString &error)
{
    const QMutexLocker locker(&mutex);

    if (!resolver)
        return;

    QMetaObject::invokeMethod(
            resolver,
            [resolver = resolver, query = std::move(query), serverIndex, response, error] {
                resolver->processResult(query, serverIndex, response, error);
            },
            Qt::QueuedConnection);
}

namespace {

const QLoggingCategory LC("dns.http3Resolver");

inline constexpr wchar_t dnsMessageHeaders[] = L"Content-Type: application/dns-message\r\n"
                                               L"Accept: application/dns-message\r\n";

// Of the 16-bit length of a DNS message over TCP
inline constexpr qsizetype dnsMessageSizeMax = 0xFFFF;

// The failover to the next server waits for it
inline constexpr int handshakeTimeout = 3 * 1000; // msecs

QString errorMessage(DWORD errorCode)
{
    LPWSTR buf = nullptr;

    // WinHTTP's errors are in its module
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE
                    | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            GetModuleHandleW(L"winhttp.dll"), errorCode, 0, (LPWSTR) &buf, 0, nullptr);

    if (!buf) {
        return QString("WinHTTP error %1").arg(errorCode);
    }

    const QString text = QString::fromWCharArray(buf).trimmed();
    LocalFree(buf);
    return text;
}

QString lastErrorMessage()
{
    return errorMessage(GetLastError());
}

LPCWSTR wideText(const QString &text)
{
    return reinterpret_cast<LPCWSTR>(text.utf16());
}

bool setOptionDword(HINTERNET handle, DWORD option, DWORD value)
{
    return WinHttpSetOption(handle, option, &value, sizeof(value));
}

DWORD queryOptionDword(HINTERNET handle, DWORD option)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    WinHttpQueryOption(handle, option, &value, &size);
    return value;
}

DWORD queryStatusCode(HINTERNET request)
{
    DWORD statusCode = 0;
    DWORD size = sizeof(statusCode);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &size, WINHTTP_NO_HEADER_INDEX);
    return statusCode;
}

// The request to a server, called back in WinHTTP's threads: deleted on its handle's closing
class Http3Request
{
public:
    Http3Request(const std::shared_ptr<DnsHttp3Owner> &owner, const DnsServersQueryPtr &query,
            int serverIndex) :
        m_serverIndex(serverIndex), m_owner(owner), m_query(query)
    {
    }
    ~Http3Request();

    void start(HINTERNET session, const DnsHttpsServer &server);

    void processStatus(DWORD status, void *info, DWORD infoLength);

private:
    QString open(HINTERNET session, const DnsHttpsServer &server);
    QString send(const QString &address);

    void receiveResponse();
    void processHeaders();
    QString responseError() const;

    void readData();
    void processReadData(DWORD size);

    void finish(const QString &error = {});
    void finishByLastError();

private:
    int m_serverIndex = -1;

    qsizetype m_readSize = 0;

    HINTERNET m_connect = nullptr;
    HINTERNET m_request = nullptr; // set with the context: calls back since then

    std::shared_ptr<DnsHttp3Owner> m_owner;
    DnsServersQueryPtr m_query; // its data is sent till the request's handle is closed
    QByteArray m_response;
    QString m_error;
};

Http3Request::~Http3Request()
{
    // Before the owner's release: its last one closes the session
    if (m_connect) {
        WinHttpCloseHandle(m_connect);
    }

    m_owner->postResult(std::move(m_query), m_serverIndex, m_response, m_error);
}

void Http3Request::start(HINTERNET session, const DnsHttpsServer &server)
{
    // May be finished and deleted when sent
    const QString error = open(session, server);

    if (!error.isEmpty()) {
        finish(error);
    }
}

void Http3Request::processStatus(DWORD status, void *info, DWORD infoLength)
{
    switch (status) {
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        receiveResponse();
        break;
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        processHeaders();
        break;
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        processReadData(infoLength);
        break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
        finish(errorMessage(static_cast<const WINHTTP_ASYNC_RESULT *>(info)->dwError));
        break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        delete this;
        break;
    }
}

QString Http3Request::open(HINTERNET session, const DnsHttpsServer &server)
{
    const QUrl &url = server.url();
    const QString address = url.host();
    const QString &verifyName = server.verifyName();
    const QString &hostName = verifyName.isEmpty() ? address : verifyName;

    // The host name is the certificate's and the HTTP host
    m_connect = WinHttpConnect(session, wideText(hostName),
            INTERNET_PORT(url.port(INTERNET_DEFAULT_HTTPS_PORT)), /*dwReserved=*/0);
    if (!m_connect) {
        return lastErrorMessage();
    }

    const QString path = QString::fromLatin1(
            url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::RemoveFragment));

    HINTERNET request = WinHttpOpenRequest(m_connect, L"POST", wideText(path),
            /*pwszVersion=*/nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);
    if (!request) {
        return lastErrorMessage();
    }

    DWORD_PTR context = DWORD_PTR(this);
    if (!WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) {
        const QString error = lastErrorMessage();
        WinHttpCloseHandle(request);
        return error;
    }

    m_request = request;

    return send(address);
}

QString Http3Request::send(const QString &address)
{
    // Else WinHTTP falls back to HTTP/1.1 after the handshake timeout
    if (!setOptionDword(m_request, WINHTTP_OPTION_HTTP_PROTOCOL_REQUIRED, TRUE)) {
        return lastErrorMessage();
    }

    // A redirect's host name would be resolved by the system's resolver, i.e. by the forwarder.
    // The server doesn't track the client by cookies
    if (!setOptionDword(m_request, WINHTTP_OPTION_DISABLE_FEATURE,
                WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS)) {
        return lastErrorMessage();
    }

    // The connection is to the address: the host name isn't resolved by the system's resolver, i.e.
    // by the forwarder
    if (!WinHttpSetOption(m_request, WINHTTP_OPTION_RESOLUTION_HOSTNAME,
                const_cast<LPWSTR>(wideText(address)), DWORD(address.size()))) {
        return lastErrorMessage();
    }

    const QByteArray &data = m_query->data;

    if (!WinHttpSendRequest(m_request, dnsMessageHeaders, DWORD(-1L),
                const_cast<char *>(data.constData()), DWORD(data.size()), DWORD(data.size()),
                DWORD_PTR(this))) {
        return lastErrorMessage();
    }

    return {};
}

void Http3Request::receiveResponse()
{
    if (!WinHttpReceiveResponse(m_request, /*lpReserved=*/nullptr)) {
        finishByLastError();
    }
}

void Http3Request::processHeaders()
{
    const QString error = responseError();
    if (!error.isEmpty()) {
        finish(error);
        return;
    }

    // A byte over the DNS message's maximum size detects a longer response
    m_response.resize(dnsMessageSizeMax + 1);

    readData();
}

QString Http3Request::responseError() const
{
    if (queryOptionDword(m_request, WINHTTP_OPTION_HTTP_PROTOCOL_USED)
            != WINHTTP_PROTOCOL_FLAG_HTTP3) {
        return QLatin1String("The response isn't by HTTP/3");
    }

    const DWORD statusCode = queryStatusCode(m_request);
    if (statusCode != HTTP_STATUS_OK) {
        return QString("HTTP status %1").arg(statusCode);
    }

    return {};
}

void Http3Request::readData()
{
    const qsizetype size = m_response.size() - m_readSize;
    if (size == 0) {
        finish(QLatin1String("The response is too long"));
        return;
    }

    if (!WinHttpReadData(m_request, m_response.data() + m_readSize, DWORD(size),
                /*lpdwNumberOfBytesRead=*/nullptr)) {
        finishByLastError();
    }
}

void Http3Request::processReadData(DWORD size)
{
    if (size == 0) {
        m_response.truncate(m_readSize);
        finish();
        return;
    }

    m_readSize += size;

    readData();
}

void Http3Request::finish(const QString &error)
{
    m_error = error;

    // Posts the result on the deletion
    if (m_request) {
        WinHttpCloseHandle(m_request); // deletes this on its closing
    } else {
        delete this;
    }
}

void Http3Request::finishByLastError()
{
    finish(lastErrorMessage());
}

void CALLBACK statusCallback(
        HINTERNET /*handle*/, DWORD_PTR context, DWORD status, LPVOID info, DWORD infoLength)
{
    // The session's and connections' handles have no context
    auto request = reinterpret_cast<Http3Request *>(context);
    if (!request)
        return;

    request->processStatus(status, info, infoLength);
}

HINTERNET openSessionHandle(DWORD flags)
{
    // No proxy: the servers are asked by their addresses
    return WinHttpOpen(/*pszAgentW=*/nullptr, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS, flags);
}

// HTTP/3 only: else it is tried first, and the fallback to TCP waits for the handshake timeout on
// every request. Windows 10's WinHTTP rejects the option.
bool enableHttp3Only(HINTERNET session)
{
    return setOptionDword(
            session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, WINHTTP_PROTOCOL_FLAG_HTTP3);
}

bool setupSession(HINTERNET session)
{
    if (WinHttpSetStatusCallback(session, statusCallback,
                WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES,
                /*dwReserved=*/0)
            == WINHTTP_INVALID_STATUS_CALLBACK)
        return false;

    if (!enableHttp3Only(session))
        return false;

    if (!setOptionDword(session, WINHTTP_OPTION_HTTP3_HANDSHAKE_TIMEOUT, handshakeTimeout))
        return false;

    constexpr int timeout = DnsServersResolver::requestTimeout;

    return WinHttpSetTimeouts(session, timeout, timeout, timeout, timeout);
}

}

DnsHttp3Resolver::DnsHttp3Resolver(QObject *parent) :
    DnsHttpsBaseResolver(parent), m_owner(std::make_shared<DnsHttp3Owner>())
{
    m_owner->resolver = this;
}

DnsHttp3Resolver::~DnsHttp3Resolver()
{
    {
        const QMutexLocker locker(&m_owner->mutex);

        m_owner->resolver = nullptr;
    }

    // The pending requests finish by their timeouts, then the owner closes the session
}

bool DnsHttp3Resolver::isSupported() const
{
    const HINTERNET session = openSessionHandle(/*flags=*/0);

    // The open() fails then with the error
    if (!session)
        return true;

    const bool supported = enableHttp3Only(session);

    WinHttpCloseHandle(session);

    return supported;
}

bool DnsHttp3Resolver::open(const QStringList &servers)
{
    return DnsHttpsBaseResolver::open(servers) && openSession();
}

void DnsHttp3Resolver::sendServerQuery(const DnsServersQueryPtr &query, int serverIndex)
{
    auto request = new Http3Request(m_owner, query, serverIndex);

    request->start(m_owner->session, servers().at(serverIndex));
}

bool DnsHttp3Resolver::openSession()
{
    HINTERNET &session = m_owner->session;
    session = openSessionHandle(WINHTTP_FLAG_ASYNC);

    if (session && setupSession(session))
        return true;

    qCWarning(LC) << "Session error:" << lastErrorMessage();

    m_owner->closeSession();

    return false;
}

void DnsHttp3Resolver::processResult(const DnsServersQueryPtr &query, int serverIndex,
        const QByteArray &response, const QString &error)
{
    if (error.isEmpty()) {
        processResponse(query, serverIndex, response);
    } else {
        processError(query, serverIndex, error);
    }
}
