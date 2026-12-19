#include "appsignutil.h"

#include <windows.h>

#include <wincrypt.h>

#include <bcrypt.h>
#include <mscat.h>
#include <softpub.h>
#include <winioctl.h>
#include <wintrust.h>

#include <algorithm>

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

    return (HRESULT_FACILITY(res) == FACILITY_WIN32) ? AppInfo::SignError : AppInfo::SignInvalid;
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

HANDLE openFile(const QString &filePath, DWORD access, DWORD flags = 0)
{
    return CreateFileW((LPCWSTR) filePath.utf16(), access,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, flags,
            nullptr);
}

HCATADMIN acquireCatAdmin()
{
    HCATADMIN hCatAdmin;

#if defined(FORT_WIN7_COMPAT)
    // Windows 7 hasn't the SHA-256 catalog API
    const bool ok = CryptCATAdminAcquireContext(&hCatAdmin, nullptr, 0);
#else
    const bool ok =
            CryptCATAdminAcquireContext2(&hCatAdmin, nullptr, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
#endif

    return ok ? hCatAdmin : nullptr;
}

class CatAdmin final
{
public:
    CatAdmin() : m_handle(acquireCatAdmin()) { }
    ~CatAdmin()
    {
        if (m_handle) {
            CryptCATAdminReleaseContext(m_handle, 0);
        }
    }

    HCATADMIN handle() const { return m_handle; }

    QByteArray calcFileHash(HANDLE hFile) const;

    HCATINFO findCatalog(const QByteArray &hash) const;
    void releaseCatalog(HCATINFO hCatInfo) const;

private:
    HCATADMIN m_handle = nullptr;
};

QByteArray CatAdmin::calcFileHash(HANDLE hFile) const
{
    BYTE hash[64];
    DWORD hashSize = sizeof(hash);

#if defined(FORT_WIN7_COMPAT)
    const bool ok = CryptCATAdminCalcHashFromFileHandle(hFile, &hashSize, hash, 0);
#else
    const bool ok =
            m_handle && CryptCATAdminCalcHashFromFileHandle2(m_handle, hFile, &hashSize, hash, 0);
#endif

    return ok ? QByteArray(reinterpret_cast<const char *>(hash), int(hashSize)) : QByteArray();
}

HCATINFO CatAdmin::findCatalog(const QByteArray &hash) const
{
    if (!m_handle || hash.isEmpty())
        return nullptr;

    return CryptCATAdminEnumCatalogFromHash(
            m_handle, (BYTE *) hash.constData(), DWORD(hash.size()), 0, nullptr);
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

    void verify();

private:
    AppInfo::SignStatus verifyEmbedded();
    AppInfo::SignStatus verifyCatalog();
    AppInfo::SignStatus verifyCatalogFile(HCATINFO hCatInfo);

    LONG verifyTrust(WINTRUST_DATA &data);

    void fillSigner(HANDLE stateData);

private:
    const HANDLE m_hFile;
    const QString &m_filePath;
    AppInfo &m_appInfo;
    CatAdmin m_catAdmin;
};

void FileSignVerifier::verify()
{
    m_appInfo.fileHash = m_catAdmin.calcFileHash(m_hFile);

    m_appInfo.signStatus = verifyEmbedded();

    if (m_appInfo.signStatus == AppInfo::SignUnsigned) {
        m_appInfo.signStatus = verifyCatalog();
    }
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

AppInfo::SignStatus FileSignVerifier::verifyCatalog()
{
    const HCATINFO hCatInfo = m_catAdmin.findCatalog(m_appInfo.fileHash);
    if (!hCatInfo)
        return AppInfo::SignUnsigned;

    const auto signStatus = verifyCatalogFile(hCatInfo);

    m_catAdmin.releaseCatalog(hCatInfo);

    return signStatus;
}

AppInfo::SignStatus FileSignVerifier::verifyCatalogFile(HCATINFO hCatInfo)
{
    CATALOG_INFO catInfo = {};
    catInfo.cbStruct = sizeof(CATALOG_INFO);

    if (!CryptCATCatalogInfoFromContext(hCatInfo, &catInfo, 0))
        return AppInfo::SignError;

    const QByteArray &hash = m_appInfo.fileHash;
    const QString memberTag = QString::fromLatin1(hash.toHex().toUpper());

    WINTRUST_CATALOG_INFO catalog = {};
    catalog.cbStruct = sizeof(WINTRUST_CATALOG_INFO);
    catalog.pcwszCatalogFilePath = catInfo.wszCatalogFile;
    catalog.pcwszMemberTag = (LPCWSTR) memberTag.utf16();
    catalog.pcwszMemberFilePath = (LPCWSTR) m_filePath.utf16();
    catalog.hMemberFile = m_hFile;
    catalog.pbCalculatedFileHash = (BYTE *) hash.constData();
    catalog.cbCalculatedFileHash = DWORD(hash.size());
#if !defined(FORT_WIN7_COMPAT)
    catalog.hCatAdmin = m_catAdmin.handle();
#endif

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

    // Before the verification: a later write changes the USN, the result isn't reused then
    readHandleFileKey(hFile, appInfo.fileKey);

    FileSignVerifier(filePath, hFile, appInfo).verify();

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
}
