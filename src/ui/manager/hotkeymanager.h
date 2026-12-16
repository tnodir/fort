#ifndef HOTKEYMANAGER_H
#define HOTKEYMANAGER_H

#include <QAction>
#include <QList>

#include <util/ioc/iocservice.h>

class IniUser;
class NativeEventFilter;

class HotKeyManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit HotKeyManager(QObject *parent = nullptr);

    bool global() const { return m_global; }

    // Sets the actions' shortcuts by the user's ini keys and registers the global hot keys
    void initialize(const IniUser &iniUser);

    void setUp() override;
    void tearDown() override;

    void addAction(QAction *action, const char *iniKey);

    void removeActions();

private slots:
    void onHotKeyPressed(int hotKeyId);

private:
    void updateShortcuts(const IniUser &iniUser);
    void updateActions();

    bool checkShortcutsChanged() const;

private:
    struct HotKeyAction
    {
        QKeyCombination key;
        const char *iniKey = nullptr;
        QAction *action = nullptr;
    };

    bool m_global = false;

    QList<HotKeyAction> m_hotKeyActions;
};

#endif // HOTKEYMANAGER_H
