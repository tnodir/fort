#ifndef REGVALUEBACKUP_H
#define REGVALUEBACKUP_H

#include <QVariant>

class RegKey;

// Sets a value, keeping the replaced one in the backup value till its revert. The backup's
// presence marks the value as tracked, e.g. after a crash. The backup keeps the value's absence as
// an empty string, so an empty string isn't restored; the REG_EXPAND_SZ type isn't kept
class RegValueBackup
{
public:
    explicit RegValueBackup(
            RegKey &reg, const QString &name, const QString &backupName, const QVariant &value);

    bool track();
    bool revert();

private:
    RegKey &m_reg;
    const QString m_name;
    const QString m_backupName;
    const QVariant m_value;
};

#endif // REGVALUEBACKUP_H
