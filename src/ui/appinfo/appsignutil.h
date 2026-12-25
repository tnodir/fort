#ifndef APPSIGNUTIL_H
#define APPSIGNUTIL_H

#include <QObject>

class AppInfo;
struct AppFileKey;

namespace AppSignUtil {

// Verifies the file's embedded or catalog signature offline, reads its content's key and hash.
// The info's hash is kept, while its file key is of the same content: the file isn't hashed again
bool getSignInfo(const QString &filePath, AppInfo &appInfo);

AppFileKey readFileKey(const QString &filePath);

// The SHA-256 of the whole content with the file's key, read before it; empty - can't be read
QByteArray readContentHash(const QString &filePath, AppFileKey &key);

}

#endif // APPSIGNUTIL_H
