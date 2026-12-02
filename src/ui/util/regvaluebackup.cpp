#include "regvaluebackup.h"

#include "regkey.h"

namespace {

// An empty string marks the value's absence
QVariant backupOf(const QVariant &value)
{
    return value.isValid() ? value : QString();
}

QVariant valueOf(const QVariant &backup)
{
    return backup.toString().isEmpty() ? QVariant() : backup;
}

}

RegValueBackup::RegValueBackup(
        RegKey &reg, const QString &name, const QString &backupName, const QVariant &value) :
    m_reg(reg), m_name(name), m_backupName(backupName), m_value(value)
{
}

// The value set already (e.g. by a crashed process) keeps its backup
bool RegValueBackup::track()
{
    const QVariant oldValue = m_reg.value(m_name);
    if (oldValue == m_value)
        return true;

    return m_reg.setValue(m_backupName, backupOf(oldValue)) && m_reg.setValue(m_name, m_value);
}

// Revert only own changes: the value may be changed by the user meanwhile
bool RegValueBackup::revert()
{
    if (m_reg.isNull())
        return false;

    if (!m_reg.contains(m_backupName))
        return true;

    if (m_reg.value(m_name) == m_value) {
        const QVariant oldValue = valueOf(m_reg.value(m_backupName));

        if (!m_reg.setOrRemoveValue(m_name, oldValue))
            return false;
    }

    return m_reg.removeValue(m_backupName);
}
