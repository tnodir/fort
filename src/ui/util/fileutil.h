#ifndef FILEUTIL_H
#define FILEUTIL_H

#include <QDateTime>
#include <QObject>

QT_FORWARD_DECLARE_CLASS(QDir)
QT_FORWARD_DECLARE_CLASS(QFile)
QT_FORWARD_DECLARE_CLASS(QFileInfo)

namespace FileUtil {

QString systemAppDescription();
QString systemApp();
bool isSystemApp(const QString &path);

QString svcHostPrefix();
QString svcHostServicePath(const QString &serviceName);
bool isSvcHostService(const QString &path, QString &serviceName);
bool isSvcHostExe(const QString &path);

// The System and a service aren't files
bool isAppFile(const QString &appPath);

// The shared Windows folder, not the user's private one of a terminal server
QString systemWindowsPath();

// The drive of Windows, e.g. "C:"
QString systemDrive();

bool isDriveFilePath(const QString &path);

quint32 driveMask();

quint32 mountedDriveMask(quint32 driveMask);

quint32 driveMaskByPath(const QString &path);

// Convert DOS device name to drive letter (A: .. Z:)
QString kernelNameToDrive(const QString &kernelName);

// Convert drive letter (A: .. Z:) to DOS device name
QString driveToKernelName(const QString &drive);

// Convert Native kernel path to Win32 path
QString kernelPathToPath(const QString &kernelPath);

// Convert Win32 path to Native kernel path
QString pathToKernelPath(const QString &path, bool lower = true);

// The share's name (\\server\share) of the user's network drive of the path (Z:\...), empty for
// others
QString drivePathNetworkName(const QString &path);

// Replace the path's drive by the network name, if it isn't empty
QString drivePathToNetworkPath(const QString &path, const QString &networkName);

// Convert Win32 path of the user's network drive to UNC path, as the driver sees it
QString networkPath(const QString &path);

QString fileName(const QString &path);
QString validFileName(const QString &name);

QString absolutePath(const QString &path);
QString pathSlash(const QString &path);
QString toNativeSeparators(const QString &path);

// Normalize the Win32 path
QString normalizePath(const QString &path);

// Convert Win32 device path (\\?\C:\path, \\?\UNC\server\share\path) to the usual one
QString devicePathToPath(const QString &devicePath);

// Get the actual case and format of a Win32 path
QString realPath(const QString &path);

bool removePath(const QString &path);
bool makePath(const QString &path);
bool makePathForFile(const QString &filePath);
bool pathExists(const QString &path);
bool fileExists(const QString &filePath);
bool isFileHidden(const QString &filePath);
qint64 fileSize(const QString &filePath); // 0 if it doesn't exist
bool removeFile(const QString &filePath);
// Replaces the existing new file at once: it stays on a failure
bool renameFile(const QString &oldFilePath, const QString &newFilePath);
bool copyFile(const QString &filePath, const QString &newFilePath);
bool replaceFile(const QString &filePath, const QString &newFilePath);
bool resetFilePermissions(const QString &filePath);
bool linkFile(const QString &filePath, const QString &linkPath);

bool removeFilesByPrefix(const QString &filePath);

// The temporary files are written to the disk only on the memory's shortage
bool setFilesTemporaryByPrefix(const QString &filePath, bool temporary);

bool readFile(const QString &filePath, QString &text);
QByteArray readFileData(const QString &filePath, qint64 maxSize = -1);

// The same as StringUtil::cryptoChecksum() of the file's data, but without loading it all
bool fileChecksum(const QString &filePath, QString &checksum);

bool writeFile(const QString &filePath, const QString &text);
bool writeFileData(const QString &filePath, const QByteArray &data);

QDateTime fileModTime(const QString &filePath);
QDateTime fileModTime(const QFileInfo &fileInfo);

QString expandPath(const QString &path);

QString currentDirectory();
bool setCurrentDirectory(const QString &path);

QString nativeAppFilePath();
QString nativeAppBinLocation();
QString appBinLocation();
QString appConfigLocation();
QString applicationsLocation();
QString documentsLocation();
QString tempLocation();

QStringList getFileNames(QDir &dir, const QString &fileNamePrefix, const QString &fileNameSuffix);
void removeOldFiles(
        QDir &dir, const QString &fileNamePrefix, const QString &fileNameSuffix, int keepFiles);
};

#endif // FILEUTIL_H
