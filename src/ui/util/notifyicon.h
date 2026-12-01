#ifndef NOTIFYICON_H
#define NOTIFYICON_H

#include <QObject>
#include <QPoint>
#include <QUuid>

#include <qwindowdefs.h>

#include <util/classhelpers.h>

QT_FORWARD_DECLARE_CLASS(QIcon)

// The notification area's icon, identified by a GUID
class NotifyIcon : public QObject
{
    Q_OBJECT

public:
    enum ActivationReason : qint8 { Trigger = 0, DoubleClick, MiddleClick, Context };

    // The icon's GUID is derived from the given one by the executable's path
    explicit NotifyIcon(const QUuid &baseGuid, QObject *parent = nullptr);
    ~NotifyIcon() override;
    CLASS_DELETE_COPY_MOVE(NotifyIcon)

    bool isVisible() const { return m_visible; }

    void setIcon(const QIcon &icon);
    void setToolTip(const QString &toolTip);

    void showMessage(const QString &title, const QString &message);

signals:
    // At the icon's point in the device-independent pixels: its anchor on a keyboard's activation
    void activated(NotifyIcon::ActivationReason reason, const QPoint &pos);
    void messageClicked();

public slots:
    void show();
    void hide();

private:
    void setupMessageWindow();
    void closeMessageWindow();

    void addIcon();
    void deleteIcon();
    void modifyIcon(quint32 flags);

    void onIconMessage(quint32 event, const QPoint &nativePos);
    void onIconSelected(const QPoint &nativePos);
    void emitActivated(NotifyIcon::ActivationReason reason, const QPoint &nativePos);
    void onTaskbarCreated();

    friend struct NotifyIconNative;

private:
    bool m_visible : 1 = false;
    bool m_ignoreNextSelect : 1 = false;

    HWND m_messageWindow = nullptr;
    HICON m_icon = nullptr;

    QUuid m_guid;
    QString m_toolTip;
};

#endif // NOTIFYICON_H
