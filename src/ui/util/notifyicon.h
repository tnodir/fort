#ifndef NOTIFYICON_H
#define NOTIFYICON_H

#include <QIcon>
#include <QObject>
#include <QRect>
#include <QUuid>

#include <qwindowdefs.h>

#include <util/classhelpers.h>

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

    // In the device-independent pixels: null when the icon isn't shown
    QRect geometry() const;

    void setIcon(const QIcon &icon);
    void setToolTip(const QString &toolTip);

    // Without the tooltip the popup's signals are emitted to show an own window instead
    void setShowToolTip(bool v);

    // Without the icon the message shows the information icon
    void showMessage(const QString &title, const QString &message, const QIcon &icon = {});

signals:
    // At the cursor on the icon in the device-independent pixels, else at the icon's anchor (a
    // keyboard's activation)
    void activated(NotifyIcon::ActivationReason reason, const QPoint &pos);
    void messageClicked();

    void popupOpened();
    void popupClosed();

public slots:
    void show();
    void hide();

private:
    void setupMessageWindow();
    void closeMessageWindow();

    // At the taskbar's DPI
    void updateIconSize();
    void updateNativeIcon();

    void addIcon();
    void deleteIcon();
    void modifyIcon(quint32 flags);

    void onIconMessage(quint32 event, const QPoint &nativePos);
    void onIconNotification(quint32 event);
    void onIconSelected(const QPoint &nativePos);
    void emitActivated(NotifyIcon::ActivationReason reason, const QPoint &nativePos);

    // In the device pixels: null when the icon isn't shown
    QRect nativeGeometry() const;
    void onTaskbarCreated();

    friend struct NotifyIconNative;

private:
    bool m_visible : 1 = false;
    bool m_ignoreNextSelect : 1 = false;
    bool m_showToolTip : 1 = true;

    HWND m_messageWindow = nullptr;
    HICON m_hicon = nullptr;

    QSize m_iconSize;
    QUuid m_guid;
    QIcon m_icon;
    QString m_toolTip;
};

#endif // NOTIFYICON_H
