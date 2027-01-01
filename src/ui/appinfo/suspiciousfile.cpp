#include "suspiciousfile.h"

#include <util/conf/confutil.h>

namespace {

struct SuspiciousFolder
{
    const char *path; // on the system drive
    const char *name;
};

// The users' folders are of any user: the program may be of another one
constexpr SuspiciousFolder suspiciousFolders[] = {
    { R"(\)", R"(\)" },
    { R"(\ProgramData\)", "ProgramData" },
    { R"(\ProgramData\Microsoft\Windows\Start Menu\Programs\Startup\)", "Startup" },
    { R"(\Users\*\AppData\Local\)", R"(AppData\Local)" },
    { R"(\Users\*\AppData\Local\Temp\)", "Temp" },
    { R"(\Users\*\AppData\Roaming\)", R"(AppData\Roaming)" },
    { R"(\Users\*\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup\)", "Startup" },
};

QString suspiciousFolderName(const QString &normPath, const QString &systemDrive)
{
    for (const auto &folder : suspiciousFolders) {
        // The wildcard doesn't match the subfolders' files
        const QString filesMask = systemDrive + folder.path + '*';

        if (ConfUtil::appTextPathMatched({ filesMask }, normPath)) {
            const bool isRoot = (folder.name[0] == '\\');

            return isRoot ? systemDrive + folder.name : QString(folder.name);
        }
    }

    return {};
}

}

SuspiciousFile::SuspiciousFile(const QString &appPath, bool isHidden, const QString &systemDrive)
{
    const QString normPath = FileUtil::normalizePath(appPath);

    if (normPath.isEmpty() || !FileUtil::isAppFile(normPath))
        return;

    m_isHidden = isHidden;
    m_folderName = suspiciousFolderName(normPath, systemDrive);
}

QString SuspiciousFile::reasonsText() const
{
    QStringList reasons;

    if (!m_folderName.isEmpty()) {
        //: The program's file is right in the folder, e.g. Temp
        reasons << tr("file in the %1 folder").arg(m_folderName);
    }

    if (m_isHidden) {
        //: The program's file has the "Hidden" attribute
        reasons << tr("hidden");
    }

    return reasons.join(", ");
}
