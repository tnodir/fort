#include "filesecurityutil.h"

#include <QDir>
#include <QLoggingCategory>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <aclapi.h>
#include <sddl.h>

#include "classhelpers.h"
#include "fileutil.h"
#include "osutil.h"

namespace {

const QLoggingCategory LC("util.fileSecurityUtil");

// The SYSTEM and the Administrators: full access, the Users: read and execute
#define SDDL_DIR_ACES  L"(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)"
#define SDDL_ROOT      L"O:BAD:ARAI" SDDL_DIR_ACES
#define SDDL_ROOT_DONE L"O:BAD:PARAI" SDDL_DIR_ACES
#define SDDL_DIR       L"O:BAD:ARAI(A;OICIID;FA;;;SY)(A;OICIID;FA;;;BA)(A;OICIID;0x1200a9;;;BU)"
#define SDDL_FILE      L"O:BAD:ARAI(A;ID;FA;;;SY)(A;ID;FA;;;BA)(A;ID;0x1200a9;;;BU)"

// Opens the files and changes their owners regardless of their rights
class FilePrivileges
{
public:
    explicit FilePrivileges();
    ~FilePrivileges();
    CLASS_DELETE_COPY_MOVE(FilePrivileges)

private:
    static constexpr DWORD privilegeCount = 2;

    struct Privileges
    {
        DWORD count = 0;
        LUID_AND_ATTRIBUTES items[privilegeCount] = {};
    };

    static PTOKEN_PRIVILEGES tokenPrivileges(Privileges &p)
    {
        return reinterpret_cast<PTOKEN_PRIVILEGES>(&p);
    }

private:
    HANDLE m_token = nullptr;
    Privileges m_oldPrivileges;
};

FilePrivileges::FilePrivileges()
{
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &m_token)) {
        m_token = nullptr;
        return;
    }

    Privileges p { .count = privilegeCount };

    p.items[0].Attributes = SE_PRIVILEGE_ENABLED;
    p.items[1].Attributes = SE_PRIVILEGE_ENABLED;

    if (LookupPrivilegeValueW(nullptr, SE_BACKUP_NAME, &p.items[0].Luid)
            && LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &p.items[1].Luid)) {
        DWORD size = sizeof(m_oldPrivileges);
        AdjustTokenPrivileges(
                m_token, FALSE, tokenPrivileges(p), size, tokenPrivileges(m_oldPrivileges), &size);
    }
}

FilePrivileges::~FilePrivileges()
{
    if (!m_token)
        return;

    if (m_oldPrivileges.count != 0) {
        AdjustTokenPrivileges(
                m_token, FALSE, tokenPrivileges(m_oldPrivileges), 0, nullptr, nullptr);
    }

    CloseHandle(m_token);
}

bool isTrustedSid(PSID sid)
{
    return IsWellKnownSid(sid, WinLocalSystemSid)
            || IsWellKnownSid(sid, WinBuiltinAdministratorsSid);
}

bool isTrustedAce(const ACCESS_ALLOWED_ACE *ace)
{
    constexpr DWORD readAccess = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;

    const ACE_HEADER &header = ace->Header;

    if (header.AceType == ACCESS_DENIED_ACE_TYPE || (header.AceFlags & INHERIT_ONLY_ACE) != 0)
        return true;

    // The other types, e.g. the conditional ones, may allow the writing too
    if (header.AceType != ACCESS_ALLOWED_ACE_TYPE)
        return false;

    return (ace->Mask & ~readAccess) == 0 || isTrustedSid(PSID(&ace->SidStart));
}

// Only the SYSTEM and the Administrators have more than the read access
bool isTrustedDacl(PACL dacl)
{
    // Everyone has the full access without a DACL
    if (!dacl)
        return false;

    for (DWORD i = 0; i < dacl->AceCount; ++i) {
        LPVOID ace = nullptr;

        if (!GetAce(dacl, i, &ace) || !isTrustedAce(static_cast<const ACCESS_ALLOWED_ACE *>(ace)))
            return false;
    }

    return true;
}

// A file or folder opened by its handle: a link itself, not its target
class SecuredFile
{
public:
    explicit SecuredFile(const QString &path);
    ~SecuredFile();
    CLASS_DELETE_COPY_MOVE(SecuredFile)

    bool isOpened() const { return m_handle != INVALID_HANDLE_VALUE; }

    bool isDir() const { return (m_info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
    bool isLink() const
    {
        return (m_info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0
                && IsReparseTagNameSurrogate(m_info.ReparseTag);
    }
    bool hasHardLinks() const { return !isDir() && m_linkCount > 1; }

    bool isTrusted() const { return m_isOwnerTrusted && m_isDaclTrusted; }
    bool isProtected() const { return m_isOwnerTrusted && m_isDaclProtected; }

    bool setSecurity(const wchar_t *sddl);
    bool removeLink();

private:
    bool open();
    bool readInfo();
    bool readSecurity();

private:
    bool m_isOwnerTrusted = false;
    bool m_isDaclTrusted = false;
    bool m_isDaclProtected = false;

    DWORD m_linkCount = 0;

    HANDLE m_handle = INVALID_HANDLE_VALUE;

    FILE_ATTRIBUTE_TAG_INFO m_info = {};

    const QString m_nativePath;
};

SecuredFile::SecuredFile(const QString &path) : m_nativePath(FileUtil::toNativeSeparators(path))
{
    if (open() && readSecurity())
        return;

    qCWarning(LC) << "Open error:" << m_nativePath << OsUtil::errorMessage();

    if (isOpened()) {
        CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
}

SecuredFile::~SecuredFile()
{
    if (isOpened()) {
        CloseHandle(m_handle);
    }
}

bool SecuredFile::open()
{
    constexpr DWORD access = FILE_READ_ATTRIBUTES | READ_CONTROL | WRITE_DAC | WRITE_OWNER;
    constexpr DWORD shareMode = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    constexpr DWORD flags = FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT;

    m_handle = CreateFileW((LPCWSTR) m_nativePath.utf16(), access, shareMode, nullptr,
            OPEN_EXISTING, flags, nullptr);

    return isOpened() && readInfo();
}

bool SecuredFile::readInfo()
{
    FILE_STANDARD_INFO standardInfo = {};

    if (!GetFileInformationByHandleEx(m_handle, FileAttributeTagInfo, &m_info, sizeof(m_info))
            || !GetFileInformationByHandleEx(
                    m_handle, FileStandardInfo, &standardInfo, sizeof(standardInfo)))
        return false;

    m_linkCount = standardInfo.NumberOfLinks;

    return true;
}

bool SecuredFile::readSecurity()
{
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;

    const DWORD errorCode = GetSecurityInfo(m_handle, SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, nullptr, &dacl, nullptr,
            &sd);
    if (errorCode != ERROR_SUCCESS) {
        OsUtil::setLastErrorCode(errorCode);
        return false;
    }

    m_isOwnerTrusted = isTrustedSid(owner);
    m_isDaclTrusted = isTrustedDacl(dacl);

    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    m_isDaclProtected = GetSecurityDescriptorControl(sd, &control, &revision)
            && (control & SE_DACL_PROTECTED) != 0;

    LocalFree(sd);

    return true;
}

bool SecuredFile::setSecurity(const wchar_t *sddl)
{
    PSECURITY_DESCRIPTOR sd = nullptr;

    // Doesn't propagate the rights to the folder's files, which would follow the links
    // An empty folder might be turned into a link before that: read its info again
    const bool ok = ConvertStringSecurityDescriptorToSecurityDescriptorW(
                            sddl, SDDL_REVISION_1, &sd, nullptr)
            && SetKernelObjectSecurity(
                    m_handle, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, sd)
            && readInfo();

    if (!ok) {
        qCWarning(LC) << "Set security error:" << m_nativePath << OsUtil::errorMessage();
    }

    LocalFree(sd);

    return ok;
}

bool SecuredFile::removeLink()
{
    const auto path = (LPCWSTR) m_nativePath.utf16();

    const bool ok = isDir() ? RemoveDirectoryW(path) : DeleteFileW(path);
    if (ok) {
        qCWarning(LC) << "Link removed:" << m_nativePath;
    } else {
        qCWarning(LC) << "Link remove error:" << m_nativePath << OsUtil::errorMessage();
    }

    return ok;
}

bool protectDirFiles(const QString &path);

bool protectFile(const QString &path)
{
    SecuredFile file(path);
    if (!file.isOpened())
        return false;

    // The owner proves nothing: the users may turn the SYSTEM's empty folder into a link
    if (file.isLink()) {
        return file.removeLink();
    }

    // The rights belong to the file, i.e. to its other names too
    if (file.hasHardLinks()) {
        return file.isTrusted() || file.removeLink();
    }

    if (!file.isDir()) {
        return file.setSecurity(SDDL_FILE);
    }

    // First the folder: then no new files are created in it by the users
    if (!file.setSecurity(SDDL_DIR))
        return false;

    return file.isLink() ? file.removeLink() : protectDirFiles(path);
}

bool protectDirFiles(const QString &path)
{
    constexpr QDir::Filters filters =
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

    const QDir dir(path);
    bool ok = true;

    const auto fileNames = dir.entryList(filters);
    for (const QString &fileName : fileNames) {
        if (!protectFile(dir.filePath(fileName))) {
            ok = false;
        }
    }

    return ok;
}

bool isLinkPath(const QString &path)
{
    const DWORD attributes =
            GetFileAttributesW((LPCWSTR) FileUtil::toNativeSeparators(path).utf16());

    return attributes != INVALID_FILE_ATTRIBUTES
            && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

}

bool FileSecurityUtil::removeDirLink(const QString &path)
{
    // Without the ending slash: it's of the link itself
    const QString linkPath = QDir::cleanPath(path);

    if (!isLinkPath(linkPath))
        return false;

    const FilePrivileges privileges;

    SecuredFile file(linkPath);

    return file.isOpened() && file.isLink() && file.removeLink();
}

bool FileSecurityUtil::protectDir(const QString &path)
{
    const FilePrivileges privileges;

    SecuredFile root(QDir::cleanPath(path));
    if (!root.isOpened())
        return false;

    if (!root.isLink()) {
        if (root.isProtected())
            return true;

        if (!root.setSecurity(SDDL_ROOT))
            return false;
    }

    if (root.isLink()) {
        qCWarning(LC) << "The folder is a link, not protected:" << path;
        return false;
    }

    // Marked as protected at the end: an interrupted or failed run is repeated the next time
    return protectDirFiles(path) && root.setSecurity(SDDL_ROOT_DONE);
}
