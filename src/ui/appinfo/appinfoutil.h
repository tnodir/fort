#ifndef APPINFOUTIL_H
#define APPINFOUTIL_H

#include <QImage>
#include <QObject>

class AppInfo;
struct AppFileKey;

namespace AppInfoUtil {

bool getInfo(const QString &appPath, AppInfo &appInfo, bool withSign = true);
QImage getIcon(const QString &appPath);

bool initThread();
void doneThread();

bool fileExists(const QString &appPath);

QDateTime fileModTime(const QString &appPath, bool &fileExists);

AppFileKey fileKey(const QString &appPath);

bool openFolder(const QString &appPath);

}

#endif // APPINFOUTIL_H
