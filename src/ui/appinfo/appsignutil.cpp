#include "appsignutil.h"

#include <QCryptographicHash>
#include <QOperatingSystemVersion>

#include <windows.h>

#include <wincrypt.h>

#include <bcrypt.h>
#include <mscat.h>
#include <softpub.h>
#include <winioctl.h>
#include <wintrust.h>

#include <algorithm>

#include <util/dateutil.h>

#include "appinfo.h"

namespace {

inline constexpr HRESULT unsignedResults[] = {
    TRUST_E_NOSIGNATURE,
    TRUST_E_SUBJECT_FORM_UNKNOWN,
    TRUST_E_PROVIDER_UNKNOWN,
};

inline constexpr HRESULT untrustedResults[] = {
    CERT_E_UNTRUSTEDROOT,
    CERT_E_UNTRUSTEDTESTROOT,
    CERT_E_CHAINING,
    CERT_E_EXPIRED,
    CERT_E_REVOKED,
    CERT_E_WRONG_USAGE,
    TRUST_E_EXPLICIT_DISTRUST,
    TRUST_E_SUBJECT_NOT_TRUSTED,
};

// Besides the Win32 ones
inline constexpr HRESULT errorResults[] = {
    TRUST_E_SYSTEM_ERROR,
    CRYPT_E_FILE_ERROR,
};

struct SignerAttr
{
    const char *name;
    LPCSTR oid;
};

// The publisher's identity: the full subject changes on the certificate's reissues
inline constexpr SignerAttr signerAttrs[] = {
    { "CN", szOID_COMMON_NAME },
    { "O", szOID_ORGANIZATION_NAME },
    { "C", szOID_COUNTRY_NAME },
};

template<size_t N>
bool containsResult(const HRESULT (&results)[N], LONG res)
{
    return std::find(std::begin(results), std::end(results), res) != std::end(results);
}

AppInfo::SignStatus signStatusByResult(LONG res)
{
    if (res == ERROR_SUCCESS)
        return AppInfo::SignValid;

    if (containsResult(unsignedResults, res))
        return AppInfo::SignUnsigned;

    if (containsResult(untrustedResults, res))
        return AppInfo::SignUntrusted;

    if (HRESULT_FACILITY(res) == FACILITY_WIN32 || containsResult(errorResults, res))
        return AppInfo::SignError;

    return AppInfo::SignInvalid;
}

QString certNameString(PCCERT_CONTEXT cert, DWORD type, void *typePara = nullptr)
{
    const DWORD size = CertGetNameStringW(cert, type, 0, typePara, nullptr, 0);
    if (size <= 1)
        return {};

    QString name(size - 1, Qt::Uninitialized);
    CertGetNameStringW(cert, type, 0, typePara, reinterpret_cast<LPWSTR>(name.data()), size);

    return name;
}

QString quotedRdnValue(const QString &value)
{
    const auto isSpecial = [](QChar c) { return QStringView(u",+=\"\\<>#;\n").contains(c); };

    if (std::none_of(value.begin(), value.end(), isSpecial))
        return value;

    return '"' + QString(value).replace('"', "\"\"") + '"';
}

QString certSigner(PCCERT_CONTEXT cert)
{
    QStringList rdns;

    for (const auto &attr : signerAttrs) {
        const QString value = certNameString(cert, CERT_NAME_ATTR_TYPE, (void *) attr.oid);
        if (!value.isEmpty()) {
            rdns.append(QLatin1String(attr.name) + '=' + quotedRdnValue(value));
        }
    }

    return rdns.join(", ");
}

QString certSubject(PCCERT_CONTEXT cert)
{
    DWORD strType = CERT_X500_NAME_STR | CERT_NAME_STR_REVERSE_FLAG;

    return certNameString(cert, CERT_NAME_RDN_TYPE, &strType);
}

QByteArray certThumbprint(PCCERT_CONTEXT cert)
{
    BYTE hash[20];
    DWORD hashSize = sizeof(hash);

    if (!CertGetCertificateContextProperty(cert, CERT_SHA1_HASH_PROP_ID, hash, &hashSize))
        return {};

    return QByteArray(reinterpret_cast<const char *>(hash), int(hashSize));
}

// The SHA-1 thumbprint of the chain's self-signed root; empty - no root
QByteArray chainRootThumbprint(const CRYPT_PROVIDER_SGNR *signer)
{
    const CRYPT_PROVIDER_CERT &root = signer->pasCertChain[signer->csCertChain - 1];
    if (!root.fSelfSigned)
        return {};

    return certThumbprint(root.pCert);
}

qint64 readFileUsn(HANDLE hFile)
{
    alignas(USN_RECORD_V3) BYTE buf[sizeof(USN_RECORD_V3) + MAX_PATH * sizeof(WCHAR)];
    DWORD size;

    if (!DeviceIoControl(
                hFile, FSCTL_READ_FILE_USN_DATA, nullptr, 0, buf, sizeof(buf), &size, nullptr))
        return 0;

    const auto header = reinterpret_cast<const USN_RECORD_COMMON_HEADER *>(buf);

    switch (header->MajorVersion) {
    case 2:
        return reinterpret_cast<const USN_RECORD_V2 *>(buf)->Usn;
    case 3:
        return reinterpret_cast<const USN_RECORD_V3 *>(buf)->Usn;
    default:
        return 0;
    }
}

void readHandleFileKey(HANDLE hFile, AppFileKey &key)
{
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(hFile, &info))
        return;

    key.volumeSerial = info.dwVolumeSerialNumber;
    key.size = (qint64(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    key.usn = readFileUsn(hFile);
    key.fileId = (quint64(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
}

// A file without USN may be written with its key unchanged
bool isKeyHashKept(const AppFileKey &key, const AppFileKey &oldKey)
{
    return key.hasUsn() && key.isSameContent(oldKey);
}

HANDLE openFile(const QString &filePath, DWORD access, DWORD flags = 0)
{
    return CreateFileW((LPCWSTR) filePath.utf16(), access,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, flags,
            nullptr);
}

// The catalog API sets the last error as HRESULT
bool isBadExeFormat(DWORD error)
{
    return HRESULT_FROM_WIN32(error) == HRESULT_FROM_WIN32(ERROR_BAD_EXE_FORMAT);
}

QByteArray calcContentHash(HANDLE hFile)
{
    if (!SetFilePointerEx(hFile, {}, nullptr, FILE_BEGIN))
        return {};

    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buf(256 * 1024, Qt::Uninitialized);
    DWORD size = 0;

    while (ReadFile(hFile, buf.data(), DWORD(buf.size()), &size, nullptr)) {
        if (size == 0) {
            return hash.result();
        }

        hash.addData(QByteArray::fromRawData(buf.constData(), int(size)));
    }

    return {};
}

#if defined(FORT_WIN7_COMPAT)
// The SHA-256 catalog API of Windows 8+, by the win7 build too: else the catalogs signing SHA-256
// hashes only aren't found and the files' hashes differ from the win10 build's
using CryptCATAdminAcquireContext2_func = BOOL(WINAPI *)(HCATADMIN *phCatAdmin,
        const GUID *pgSubsystem, PCWSTR pwszHashAlgorithm, const void *pStrongHashPolicy,
        DWORD dwFlags);
using CryptCATAdminCalcHashFromFileHandle2_func = BOOL(WINAPI *)(
        HCATADMIN hCatAdmin, HANDLE hFile, DWORD *pcbHash, BYTE *pbHash, DWORD dwFlags);

struct CatAdminApi2
{
    CryptCATAdminAcquireContext2_func acquireContext2 = nullptr;
    CryptCATAdminCalcHashFromFileHandle2_func calcHashFromFileHandle2 = nullptr;
};

const CatAdminApi2 &catAdminApi2()
{
    static const CatAdminApi2 api = [] {
        CatAdminApi2 api;

        const HMODULE hModule = GetModuleHandleW(L"wintrust.dll");
        if (hModule) {
            api.acquireContext2 = reinterpret_cast<CryptCATAdminAcquireContext2_func>(
                    GetProcAddress(hModule, "CryptCATAdminAcquireContext2"));
            api.calcHashFromFileHandle2 =
                    reinterpret_cast<CryptCATAdminCalcHashFromFileHandle2_func>(
                            GetProcAddress(hModule, "CryptCATAdminCalcHashFromFileHandle2"));
        }

        return api;
    }();

    return api;
}

#    define acquireCatAdminContext2         catAdminApi2().acquireContext2
#    define calcCatAdminHashFromFileHandle2 catAdminApi2().calcHashFromFileHandle2

// Windows 7 without the updates hasn't the SHA-256 catalog API
bool hasCatAdminApi2()
{
    const CatAdminApi2 &api = catAdminApi2();

    return api.acquireContext2 && api.calcHashFromFileHandle2;
}

// The system catalogs of Windows 7 list the SHA-1 hashes only: its SHA-256 API doesn't find them
bool hasSha1Catalogs()
{
    return hasCatAdminApi2()
            && QOperatingSystemVersion::current() < QOperatingSystemVersion::Windows8;
}
#else
#    define acquireCatAdminContext2         CryptCATAdminAcquireContext2
#    define calcCatAdminHashFromFileHandle2 CryptCATAdminCalcHashFromFileHandle2

constexpr bool hasCatAdminApi2()
{
    return true;
}

constexpr bool hasSha1Catalogs()
{
    return false;
}
#endif

class CatAdmin final
{
public:
    explicit CatAdmin(bool isApi2 = hasCatAdminApi2());
    ~CatAdmin();

    // The SHA-256 context for WinVerifyTrust(), else null
    HCATADMIN hashAdmin() const { return m_isApi2 ? m_handle : nullptr; }

    QByteArray calcFileHash(HANDLE hFile) const;

    HCATINFO nextCatalog(const QByteArray &hash, HCATINFO hPrevCatInfo, bool &ok) const;
    void releaseCatalog(HCATINFO hCatInfo) const;

private:
    bool m_isApi2 = false;

    HCATADMIN m_handle = nullptr;
};

CatAdmin::CatAdmin(bool isApi2) : m_isApi2(isApi2)
{
    const bool ok = m_isApi2
            ? acquireCatAdminContext2(&m_handle, nullptr, BCRYPT_SHA256_ALGORITHM, nullptr, 0)
            : CryptCATAdminAcquireContext(&m_handle, nullptr, 0);

    if (!ok) {
        m_handle = nullptr;
    }
}

CatAdmin::~CatAdmin()
{
    if (m_handle) {
        CryptCATAdminReleaseContext(m_handle, 0);
    }
}

QByteArray CatAdmin::calcFileHash(HANDLE hFile) const
{
    BYTE hash[64];
    DWORD hashSize = sizeof(hash);

    const bool ok = m_isApi2
            ? (m_handle && calcCatAdminHashFromFileHandle2(m_handle, hFile, &hashSize, hash, 0))
            : CryptCATAdminCalcHashFromFileHandle(hFile, &hashSize, hash, 0);

    return ok ? QByteArray(reinterpret_cast<const char *>(hash), int(hashSize)) : QByteArray();
}

// The next catalog listing the hash: the previous one is released.
// Null with ok - no more catalogs, else the search failed.
HCATINFO CatAdmin::nextCatalog(const QByteArray &hash, HCATINFO hPrevCatInfo, bool &ok) const
{
    ok = m_handle && !hash.isEmpty();
    if (!ok)
        return nullptr;

    const HCATINFO hCatInfo = CryptCATAdminEnumCatalogFromHash(m_handle, (BYTE *) hash.constData(),
            DWORD(hash.size()), 0, hPrevCatInfo ? &hPrevCatInfo : nullptr);

    ok = hCatInfo || GetLastError() == ERROR_NOT_FOUND;

    return hCatInfo;
}

void CatAdmin::releaseCatalog(HCATINFO hCatInfo) const
{
    CryptCATAdminReleaseCatalogContext(m_handle, hCatInfo, 0);
}

class FileSignVerifier final
{
public:
    explicit FileSignVerifier(const QString &filePath, HANDLE hFile, AppInfo &appInfo) :
        m_hFile(hFile), m_filePath(filePath), m_appInfo(appInfo)
    {
    }

    void verify(bool isHashKept);

private:
    bool calcFileHash();

    AppInfo::SignStatus verifyEmbedded();
    AppInfo::SignStatus verifyCatalogs(bool isHashKept);
    AppInfo::SignStatus verifySha1Catalog();
    AppInfo::SignStatus verifyCatalog(const CatAdmin &catAdmin, const QByteArray &hash);
    AppInfo::SignStatus verifyCatalogFile(
            const CatAdmin &catAdmin, const QByteArray &hash, HCATINFO hCatInfo);

    LONG verifyTrust(WINTRUST_DATA &data);

    void fillSigner(HANDLE stateData);

private:
    const HANDLE m_hFile;
    const QString &m_filePath;
    AppInfo &m_appInfo;
    CatAdmin m_catAdmin;
};

void FileSignVerifier::verify(bool isHashKept)
{
    const bool isDigest = isHashKept || calcFileHash();

    m_appInfo.signStatus = verifyEmbedded();

    // The catalogs don't list a file without the digest
    if (isDigest && m_appInfo.signStatus == AppInfo::SignUnsigned) {
        m_appInfo.signStatus = verifyCatalogs(isHashKept);
    }
}

// False - an executable without the Authenticode digest, e.g. with data after its signature: it's
// identified by its whole content
bool FileSignVerifier::calcFileHash()
{
    m_appInfo.fileHash = m_catAdmin.calcFileHash(m_hFile);

    if (!m_appInfo.fileHash.isEmpty() || !isBadExeFormat(GetLastError()))
        return true;

    m_appInfo.fileHash = calcContentHash(m_hFile);

    return false;
}

AppInfo::SignStatus FileSignVerifier::verifyEmbedded()
{
    WINTRUST_FILE_INFO fileInfo = {};
    fileInfo.cbStruct = sizeof(WINTRUST_FILE_INFO);
    fileInfo.pcwszFilePath = (LPCWSTR) m_filePath.utf16();
    fileInfo.hFile = m_hFile;

    WINTRUST_DATA data = {};
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &fileInfo;

    return signStatusByResult(verifyTrust(data));
}

AppInfo::SignStatus FileSignVerifier::verifyCatalogs(bool isHashKept)
{
    const auto signStatus = verifyCatalog(m_catAdmin, m_appInfo.fileHash);

    if (signStatus == AppInfo::SignUnsigned) {
        return hasSha1Catalogs() ? verifySha1Catalog() : signStatus;
    }

    // The kept hash may be of the whole content of a file without the digest
    return (isHashKept && !calcFileHash()) ? AppInfo::SignUnsigned : signStatus;
}

AppInfo::SignStatus FileSignVerifier::verifySha1Catalog()
{
    const CatAdmin sha1CatAdmin(/*isApi2=*/false);

    const QByteArray hash = sha1CatAdmin.calcFileHash(m_hFile);

    // A file without the digest, its hash is kept
    if (hash.isEmpty() && isBadExeFormat(GetLastError()))
        return AppInfo::SignUnsigned;

    return verifyCatalog(sha1CatAdmin, hash);
}

// The file may be listed by several catalogs: the first valid one's signature, else the first one's
AppInfo::SignStatus FileSignVerifier::verifyCatalog(
        const CatAdmin &catAdmin, const QByteArray &hash)
{
    auto signStatus = AppInfo::SignUnsigned;

    bool ok = false;
    HCATINFO hCatInfo = nullptr;
    while ((hCatInfo = catAdmin.nextCatalog(hash, hCatInfo, ok))) {
        const auto catalogStatus = verifyCatalogFile(catAdmin, hash, hCatInfo);

        if (catalogStatus == AppInfo::SignValid) {
            catAdmin.releaseCatalog(hCatInfo);
            return catalogStatus;
        }

        if (signStatus == AppInfo::SignUnsigned) {
            signStatus = catalogStatus;
        }
    }

    // A valid catalog may be not found by the failed search
    return ok ? signStatus : AppInfo::SignError;
}

AppInfo::SignStatus FileSignVerifier::verifyCatalogFile(
        const CatAdmin &catAdmin, const QByteArray &hash, HCATINFO hCatInfo)
{
    CATALOG_INFO catInfo = {};
    catInfo.cbStruct = sizeof(CATALOG_INFO);

    if (!CryptCATCatalogInfoFromContext(hCatInfo, &catInfo, 0))
        return AppInfo::SignError;

    const QString memberTag = QString::fromLatin1(hash.toHex().toUpper());

    WINTRUST_CATALOG_INFO catalog = {};
    catalog.cbStruct = sizeof(WINTRUST_CATALOG_INFO);
    catalog.pcwszCatalogFilePath = catInfo.wszCatalogFile;
    catalog.pcwszMemberTag = (LPCWSTR) memberTag.utf16();
    catalog.pcwszMemberFilePath = (LPCWSTR) m_filePath.utf16();
    catalog.hMemberFile = m_hFile;
    catalog.pbCalculatedFileHash = (BYTE *) hash.constData();
    catalog.cbCalculatedFileHash = DWORD(hash.size());
    catalog.hCatAdmin = catAdmin.hashAdmin();

    WINTRUST_DATA data = {};
    data.dwUnionChoice = WTD_CHOICE_CATALOG;
    data.pCatalog = &catalog;

    return signStatusByResult(verifyTrust(data));
}

LONG FileSignVerifier::verifyTrust(WINTRUST_DATA &data)
{
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;

    data.cbStruct = sizeof(WINTRUST_DATA);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    // Offline: the firewall mustn't wait for the network, filtered by itself
    data.dwProvFlags = WTD_REVOCATION_CHECK_NONE | WTD_CACHE_ONLY_URL_RETRIEVAL;

    const HWND hwnd = HWND(INVALID_HANDLE_VALUE); // no interactive user

    const LONG res = WinVerifyTrust(hwnd, &action, &data);
    if (res == ERROR_SUCCESS) {
        fillSigner(data.hWVTStateData);
    }

    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(hwnd, &action, &data);

    return res;
}

void FileSignVerifier::fillSigner(HANDLE stateData)
{
    const auto provData = WTHelperProvDataFromStateData(stateData);
    const auto signer = provData ? WTHelperGetProvSignerFromChain(provData, 0, FALSE, 0) : nullptr;
    if (!signer || signer->csCertChain == 0)
        return;

    const PCCERT_CONTEXT cert = signer->pasCertChain[0].pCert;

    m_appInfo.signer = certSigner(cert);
    m_appInfo.signerName = certNameString(cert, CERT_NAME_SIMPLE_DISPLAY_TYPE);
    m_appInfo.signerSubject = certSubject(cert);
    m_appInfo.signerRoot = chainRootThumbprint(signer);
}

}

namespace AppSignUtil {

bool getSignInfo(const QString &filePath, AppInfo &appInfo)
{
    const HANDLE hFile = openFile(filePath, GENERIC_READ, FILE_FLAG_SEQUENTIAL_SCAN);
    if (hFile == INVALID_HANDLE_VALUE) {
        appInfo.signStatus = AppInfo::SignError;
        return false;
    }

    const AppFileKey oldKey = appInfo.fileKey;

    // Before the verification: a later write changes the USN, the result isn't reused then
    readHandleFileKey(hFile, appInfo.fileKey);

    const bool isHashKept = isKeyHashKept(appInfo.fileKey, oldKey) && !appInfo.fileHash.isEmpty();

    FileSignVerifier(filePath, hFile, appInfo).verify(isHashKept);

    appInfo.signCheckTime = DateUtil::now();

    CloseHandle(hFile);

    return true;
}

AppFileKey readFileKey(const QString &filePath)
{
    AppFileKey key;

    const HANDLE hFile = openFile(filePath, FILE_READ_ATTRIBUTES);
    if (hFile != INVALID_HANDLE_VALUE) {
        readHandleFileKey(hFile, key);
        CloseHandle(hFile);
    }

    return key;
}

QByteArray readContentHash(const QString &filePath, AppFileKey &key)
{
    const HANDLE hFile = openFile(filePath, GENERIC_READ, FILE_FLAG_SEQUENTIAL_SCAN);
    if (hFile == INVALID_HANDLE_VALUE)
        return {};

    readHandleFileKey(hFile, key);

    const QByteArray hash = calcContentHash(hFile);

    CloseHandle(hFile);

    return hash;
}
}
