#ifndef FILESECURITYUTIL_H
#define FILESECURITYUTIL_H

#include <QString>

class FileSecurityUtil
{
public:
    // Returns true, if the path was a link: the link itself is removed, not its target
    static bool removeDirLink(const QString &path);

    /* Only the SYSTEM and the Administrators may write into the folder and own its files, the
     * Users read them. A folder already protected is left as is, with the rights an administrator
     * gave after it. The links in it are removed, except the hard ones to the files owned and
     * written by the SYSTEM and the Administrators only: these files are left as is. */
    static bool protectDir(const QString &path);
};

#endif // FILESECURITYUTIL_H
