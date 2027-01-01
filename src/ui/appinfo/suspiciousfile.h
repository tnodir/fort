#ifndef SUSPICIOUSFILE_H
#define SUSPICIOUSFILE_H

#include <QCoreApplication>

#include <util/fileutil.h>

// The reasons to warn about a program's file: no check of its content
class SuspiciousFile
{
    Q_DECLARE_TR_FUNCTIONS(SuspiciousFile)

public:
    // The System and the services have no reasons
    explicit SuspiciousFile(const QString &appPath, bool isHidden,
            const QString &systemDrive = FileUtil::systemDrive());

    bool isHidden() const { return m_isHidden; }

    // The file is right in the folder, where programs are rarely installed
    const QString &folderName() const { return m_folderName; }

    // Empty without the reasons
    QString reasonsText() const;

private:
    bool m_isHidden = false;

    QString m_folderName;
};

#endif // SUSPICIOUSFILE_H
