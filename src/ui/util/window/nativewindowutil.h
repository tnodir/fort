#ifndef NATIVEWINDOWUTIL_H
#define NATIVEWINDOWUTIL_H

#include <QRect>
#include <qwindowdefs.h>

#include <qt_windows.h>

QT_FORWARD_DECLARE_CLASS(QWidget)

// The windows' native handles and geometry, in the device pixels
class NativeWindowUtil
{
public:
    static HWND toHwnd(WId wid) { return reinterpret_cast<HWND>(wid); }
    static HWND windowHwnd(QWidget *window);

    // In the parent's client coordinates, else in the screen's
    static QRect windowRect(HWND hwnd, HWND parent = nullptr);
    static QRect clientRect(HWND hwnd);

    // Of the monitor nearest to the window
    static QRect monitorRect(HWND hwnd);

    // A point of the screen in the device-independent pixels
    static QPoint toLogicalPos(const QPoint &pos);
    static QRect toLogicalRect(const QRect &rect);

    // The widget's geometry follows the native one at once (exact in the device-independent
    // pixels): else the native show after its show event applies the widget's own geometry
    static void syncWidgetGeometry(QWidget *window);

    // At the window's DPI; at the system one in the Windows 7 build
    static QSize smallIconSize(HWND hwnd);
    static QSize largeIconSize(HWND hwnd);

    // The primary taskbar
    static HWND taskbarHwnd();

    // A hidden top-level window: unlike a message-only one, it gets the broadcast messages
    static HWND createMessageWindow(const wchar_t *className, WNDPROC windowProc);

    // The Explorer's broadcast of its taskbar's creation
    static UINT taskbarCreatedMessage();
    static bool allowTaskbarCreatedMessage(HWND hwnd);
};

#endif // NATIVEWINDOWUTIL_H
