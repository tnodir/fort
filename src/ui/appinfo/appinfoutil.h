#ifndef APPINFOUTIL_H
#define APPINFOUTIL_H

#include <QImage>
#include <QObject>

class AppInfo;
struct AppFileKey;

struct AppPathInfo
{
    bool isHidden = false;

    QString realPath; // in the file's actual case, empty for a missing file
};

namespace AppInfoUtil {

bool getInfo(const QString &appPath, AppInfo &appInfo, bool withSign);
QImage getIcon(const QString &appPath);

void initThread();
void doneThread();

bool fileExists(const QString &appPath);

AppPathInfo pathInfo(const QString &appPath);

QDateTime fileModTime(const QString &appPath, bool &fileExists);

AppFileKey fileKey(const QString &appPath);
QByteArray contentHash(const QString &appPath, AppFileKey &key);
bool signInfo(const QString &appPath, AppInfo &appInfo);

bool openFolder(const QString &appPath);

}

#endif // APPINFOUTIL_H
