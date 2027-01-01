#include "fileutil.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimeZone>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>
#include <winnetwk.h>

namespace FileUtil {

Q_STATIC_ASSERT(sizeof(wchar_t) == sizeof(QChar));

QString systemAppDescription()
{
    return QStringLiteral("NT Kernel & System");
}

QString systemApp()
{
    return QStringLiteral("System");
}

bool isSystemApp(const QString &path)
{
    return QString::compare(path, systemApp(), Qt::CaseInsensitive) == 0;
}

QString svcHostPrefix()
{
    return QStringLiteral(R"(\svchost\)");
}

QString svcHostServicePath(const QString &serviceName)
{
    return svcHostPrefix() + serviceName;
}

bool isSvcHostService(const QString &path, QString &serviceName)
{
    if (!path.startsWith(svcHostPrefix(), Qt::CaseInsensitive))
        return false;

    serviceName = path.mid(svcHostPrefix().size());

    return true;
}

QString svcHostExePath()
{
    wchar_t buf[MAX_PATH];
    const UINT len = GetSystemDirectoryW(buf, MAX_PATH);

    return QString::fromWCharArray(buf, int(len)) + R"(\svchost.exe)";
}

bool isSvcHostExe(const QString &path)
{
    static const QString exePath = svcHostExePath();

    return QString::compare(path, exePath, Qt::CaseInsensitive) == 0;
}

bool isAppFile(const QString &appPath)
{
    QString serviceName;
    return !isSystemApp(appPath) && !isSvcHostService(appPath, serviceName);
}

QString systemWindowsPath()
{
    wchar_t buf[MAX_PATH];
    const UINT len = GetSystemWindowsDirectoryW(buf, MAX_PATH);

    return QString::fromWCharArray(buf, int(len));
}

QString systemDrive()
{
    return systemWindowsPath().left(2);
}

bool isDriveFilePath(const QString &path)
{
    return path.size() > 1 && path[0].isLetter() && path[1] == ':';
}

quint32 driveMask()
{
    return GetLogicalDrives();
}

// Unlike FSCTL_IS_VOLUME_MOUNTED on the opened volume, it does not require the admin rights
static bool isDriveMounted(WCHAR drive)
{
    const WCHAR rootPath[] = { drive, L':', L'\\', L'\0' };

    DWORD oldErrorMode;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &oldErrorMode);

    const bool ok =
            GetVolumeInformationW(rootPath, nullptr, 0, nullptr, nullptr, nullptr, nullptr, 0);

    SetThreadErrorMode(oldErrorMode, nullptr);

    return ok;
}

quint32 mountedDriveMask(quint32 driveMask)
{
    quint32 mask = driveMask;
    while (mask != 0) {
        unsigned long index;
        if (!_BitScanForward(&index, mask))
            break;

        const quint32 bit = (1u << index);

        if (!isDriveMounted(L'A' + index)) {
            driveMask ^= bit;
        }

        mask ^= bit;
    }

    return driveMask;
}

quint32 driveMaskByPath(const QString &path)
{
    if (!isDriveFilePath(path))
        return 0;

    const char16_t c = path.at(0).toUpper().unicode();
    if (Q_UNLIKELY(c < 'A' || c > 'Z'))
        return 0;

    return 1U << (c - 'A');
}

// Convert "\\Device\\HarddiskVolume1" to "C:"
QString kernelNameToDrive(const QString &kernelName)
{
    if (kernelName.isEmpty())
        return QString();

    const QString kernelNameLower = kernelName.toLower();

    const auto drives = QDir::drives();

    for (const QFileInfo &fi : drives) {
        const QString driveName = fi.path().left(2);
        const QString driveKernelName = driveToKernelName(driveName);

        if (kernelNameLower == driveKernelName.toLower()) {
            return driveName;
        }
    }
    return QString();
}

// Convert "C:" to "\\Device\\HarddiskVolume1"
QString driveToKernelName(const QString &drive)
{
    char driveName[3] = { drive.at(0).toLatin1(), ':', '\0' };

    char buf[MAX_PATH];
    const int len = QueryDosDeviceA((LPCSTR) driveName, buf, MAX_PATH);

    return (len > 0) ? QString::fromLatin1(buf) : QString();
}

inline QString getKernelName(const QString &kernelPath)
{
    const QLatin1Char sep('\\');

    if (kernelPath.startsWith(sep)) {
        const int sepPos1 = kernelPath.indexOf(sep, 1);
        if (sepPos1 > 0) {
            const int sepPos2 = kernelPath.indexOf(sep, sepPos1 + 1);
            if (sepPos2 > 0) {
                return kernelPath.left(sepPos2);
            }
        }
    }

    return QString();
}

// Convert "\\Device\\HarddiskVolume1\\path" to "C:\\path"
QString kernelPathToPath(const QString &kernelPath)
{
    const QString kernelName = getKernelName(kernelPath);
    const QString driveName = kernelNameToDrive(kernelName);

    if (!driveName.isEmpty()) {
        return driveName + kernelPath.mid(kernelName.size());
    }

    return kernelPath;
}

inline QString convertDrivePathToKernelPath(const QString &path)
{
    if (path.at(1) == ':') {
        const QString drive = path.left(2);
        return driveToKernelName(drive) + path.mid(2);
    }

    return path;
}

inline QString convertPathToKernelPath(const QString &path)
{
    if (path.size() <= 1)
        return path;

    const QString kernelPath = convertDrivePathToKernelPath(path);

    return toNativeSeparators(kernelPath);
}

// Convert "C:\\path" to "\\Device\\HarddiskVolume1\\path"
QString pathToKernelPath(const QString &path, bool lower)
{
    if (isSystemApp(path))
        return systemApp();

    const QString kernelPath = convertPathToKernelPath(path);

    return lower ? kernelPath.toLower() : kernelPath;
}

// Convert "Z:" to "\\\\server\\share"
inline QString driveToNetworkName(const QString &drive)
{
    wchar_t buf[1024];
    DWORD len = DWORD(std::size(buf));

    const DWORD res = WNetGetConnectionW((LPCWSTR) drive.utf16(), buf, &len);

    // The remembered drive, not connected in this logon session, has the name too
    if (res != NO_ERROR && res != ERROR_CONNECTION_UNAVAIL)
        return {};

    return QString::fromWCharArray(buf);
}

inline bool isDriveRootedPath(const QString &path)
{
    return path.size() > 2 && isDriveFilePath(path) && (path[2] == '\\' || path[2] == '/');
}

QString drivePathNetworkName(const QString &path)
{
    return isDriveRootedPath(path) ? driveToNetworkName(path.left(2)) : QString();
}

QString drivePathToNetworkPath(const QString &path, const QString &networkName)
{
    if (networkName.isEmpty() || !isDriveRootedPath(path))
        return path;

    return networkName + path.mid(2);
}

// Convert "Z:\\path" to "\\\\server\\share\\path"
QString networkPath(const QString &path)
{
    return drivePathToNetworkPath(path, drivePathNetworkName(path));
}

void pathDriveToUpper(QString &path)
{
    const int endIndex = isDriveFilePath(path) ? 1 : (path[0] == '[' ? path.indexOf(']', 1) : 0);

    for (int i = 0; i < endIndex; ++i) {
        path[i] = path[i].toUpper();
    }
}

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

QString validFileName(const QString &name)
{
    static const QRegularExpression invalidChars(R"([\\/:*?"<>|\x00-\x1f])");

    return QString(name).replace(invalidChars, "_");
}

QString absolutePath(const QString &path)
{
    return QDir(path).absolutePath();
}

QString pathSlash(const QString &path)
{
    const QLatin1Char slash('/');
    return path.endsWith(slash) ? path : path + slash;
}

QString toNativeSeparators(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

QString normalizePath(const QString &path)
{
    if (path.isEmpty())
        return {};

    const QString pathTrimmed = path.trimmed();
    if (pathTrimmed.isEmpty())
        return {};

    if (isSystemApp(pathTrimmed))
        return systemApp();

    QString pathLower = pathTrimmed.toLower();

    pathDriveToUpper(pathLower);

    return toNativeSeparators(pathLower);
}

QString devicePathToPath(const QString &devicePath)
{
    const QString devicePrefix = R"(\\?\)";
    const QString networkPrefix = R"(\\?\UNC\)";

    if (devicePath.startsWith(networkPrefix)) {
        return R"(\\)" + devicePath.mid(networkPrefix.size());
    }

    return devicePath.startsWith(devicePrefix) ? devicePath.mid(devicePrefix.size()) : devicePath;
}

inline QString realPathByHandle(HANDLE fileHandle)
{
    DWORD pathLen = GetFinalPathNameByHandleW(fileHandle, nullptr, 0, FILE_NAME_NORMALIZED);
    if (pathLen == 0)
        return {};

    // pathLen includes the null terminator
    QVarLengthArray<BYTE, 4096> pathBuf(pathLen * sizeof(wchar_t));
    LPWSTR pathData = (LPWSTR) pathBuf.data();

    pathLen = GetFinalPathNameByHandleW(fileHandle, pathData, pathLen, FILE_NAME_NORMALIZED);
    if (pathLen == 0)
        return {};

    // pathLen does not include the null terminator
    return devicePathToPath(QString::fromWCharArray(pathData, pathLen));
}

QString realPath(const QString &path)
{
    if (path.isEmpty())
        return path;

    constexpr DWORD shareMode = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

    const HANDLE fileHandle = CreateFileW((LPCWSTR) path.utf16(), GENERIC_READ, shareMode, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS /* open dir */, nullptr);

    QString resPath;
    if (fileHandle != INVALID_HANDLE_VALUE) {
        resPath = realPathByHandle(fileHandle);

        CloseHandle(fileHandle);
    }

    return resPath.compare(path, Qt::CaseInsensitive) == 0 ? resPath : path;
}

bool removePath(const QString &path)
{
    return QDir(path).removeRecursively();
}

bool makePath(const QString &path)
{
    return QDir().mkpath(path);
}

bool makePathForFile(const QString &filePath)
{
    return QFileInfo(filePath).dir().mkpath(".");
}

bool pathExists(const QString &path)
{
    return QDir(path).exists();
}

bool fileExists(const QString &filePath)
{
    return QFileInfo::exists(filePath);
}

bool isFileHidden(const QString &filePath)
{
    return QFileInfo(filePath).isHidden();
}

qint64 fileSize(const QString &filePath)
{
    return QFileInfo(filePath).size();
}

bool removeFile(const QString &filePath)
{
    return QFile::remove(filePath);
}

bool renameFile(const QString &oldFilePath, const QString &newFilePath)
{
    const QString oldPath = toNativeSeparators(oldFilePath);
    const QString newPath = toNativeSeparators(newFilePath);

    return MoveFileExW(
            (LPCWSTR) oldPath.utf16(), (LPCWSTR) newPath.utf16(), MOVEFILE_REPLACE_EXISTING);
}

bool copyFile(const QString &filePath, const QString &newFilePath)
{
    return QFile::copy(filePath, newFilePath);
}

bool replaceFile(const QString &filePath, const QString &newFilePath)
{
    FileUtil::removeFile(newFilePath);

    return FileUtil::copyFile(filePath, newFilePath);
}

bool resetFilePermissions(const QString &filePath)
{
    return QFile::setPermissions(filePath, QFile::ReadOther | QFile::WriteOther);
}

bool linkFile(const QString &filePath, const QString &linkPath)
{
    return QFile::link(filePath, linkPath);
}

namespace {

template<typename Func>
bool forEachFileByPrefix(const QString &filePath, Func func)
{
    const QFileInfo fi(filePath);
    const QDir dir = fi.dir();

    const auto fileNames = dir.entryList({ fi.fileName() + '*' }, QDir::Files);
    for (const auto &fileName : fileNames) {
        if (!func(dir.filePath(fileName)))
            return false;
    }
    return true;
}

}

bool removeFilesByPrefix(const QString &filePath)
{
    return forEachFileByPrefix(filePath, removeFile);
}

bool setFilesTemporaryByPrefix(const QString &filePath, bool temporary)
{
    const DWORD attributes = temporary ? FILE_ATTRIBUTE_TEMPORARY : FILE_ATTRIBUTE_NORMAL;

    return forEachFileByPrefix(filePath, [=](const QString &path) {
        return SetFileAttributesW((LPCWSTR) toNativeSeparators(path).utf16(), attributes);
    });
}

bool readFile(const QString &filePath, QString &text)
{
    QFile file(filePath);
    if (!file.open(QFile::ReadOnly))
        return false;

    text = QString::fromUtf8(file.readAll());

    return true;
}

QByteArray readFileData(const QString &filePath, qint64 maxSize)
{
    QFile file(filePath);
    if (!file.open(QFile::ReadOnly))
        return QByteArray();

    return (maxSize <= 0) ? file.readAll() : file.read(maxSize);
}

bool fileChecksum(const QString &filePath, QString &checksum)
{
    QFile file(filePath);
    if (!file.open(QFile::ReadOnly))
        return false;

    QCryptographicHash cryptoHash(QCryptographicHash::Sha256);
    if (!cryptoHash.addData(&file))
        return false;

    checksum = QString::fromLatin1(cryptoHash.result().toHex());

    return true;
}

bool writeFile(const QString &filePath, const QString &text)
{
    return writeFileData(filePath, text.toUtf8());
}

bool writeFileData(const QString &filePath, const QByteArray &data)
{
    makePathForFile(filePath); // create destination directory

    QFile file(filePath);
    if (!file.open(QFile::WriteOnly | QFile::Truncate))
        return false;

    return file.write(data) == data.size() && file.flush();
}

QDateTime fileModTime(const QString &filePath)
{
    const QFileInfo fi(filePath);
    return fileModTime(fi);
}

QDateTime fileModTime(const QFileInfo &fileInfo)
{
    return fileInfo.lastModified(
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            QTimeZone::UTC
#endif
    );
}

QString expandPath(const QString &path)
{
    constexpr int maxPathSize = 4096;
    wchar_t buf[maxPathSize];
    const int n = ExpandEnvironmentStringsW((LPCWSTR) path.utf16(), buf, maxPathSize);
    return (n > 0 && n < maxPathSize) ? QString::fromUtf16((const char16_t *) buf) : QString();
}

QString currentDirectory()
{
    return QDir::currentPath();
}

bool setCurrentDirectory(const QString &path)
{
    return QDir::setCurrent(path);
}

QString nativeAppFilePath()
{
    constexpr int maxPathSize = 4096;
    wchar_t buf[maxPathSize];
    const int n = GetModuleFileNameW(nullptr, buf, maxPathSize);
    return (n > 0 && n < maxPathSize) ? QString::fromUtf16((const char16_t *) buf) : QString();
}

QString nativeAppBinLocation()
{
    const QFileInfo fi(nativeAppFilePath());
    return fi.path();
}

QString appBinLocation()
{
    return QCoreApplication::applicationDirPath();
}

QString appConfigLocation()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString applicationsLocation()
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
}

QString documentsLocation()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

QString tempLocation()
{
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation);
}

QStringList getFileNames(QDir &dir, const QString &fileNamePrefix, const QString &fileNameSuffix)
{
    return dir.entryList({ fileNamePrefix + '*' + fileNameSuffix }, QDir::Files, QDir::Time);
}

void removeOldFiles(
        QDir &dir, const QString &fileNamePrefix, const QString &fileNameSuffix, int keepFiles)
{
    const auto fileNames = getFileNames(dir, fileNamePrefix, fileNameSuffix);

    for (const QString &fileName : fileNames) {
        if (--keepFiles <= 0) {
            dir.remove(fileName);
        }
    }
}

}
