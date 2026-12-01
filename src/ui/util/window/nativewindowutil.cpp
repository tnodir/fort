#include "nativewindowutil.h"

#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <QWindow>

namespace {

QRect toQRect(const RECT &r)
{
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

QSize iconSize(HWND hwnd, int cxIndex, int cyIndex)
{
#if defined(FORT_WIN7_COMPAT)
    // Windows 7 hasn't GetDpiForWindow() and GetSystemMetricsForDpi()
    Q_UNUSED(hwnd);
#else
    const UINT dpi = hwnd ? GetDpiForWindow(hwnd) : 0;
    if (dpi != 0) {
        return QSize(GetSystemMetricsForDpi(cxIndex, dpi), GetSystemMetricsForDpi(cyIndex, dpi));
    }
#endif

    return QSize(GetSystemMetrics(cxIndex), GetSystemMetrics(cyIndex));
}

}

HWND NativeWindowUtil::windowHwnd(QWidget *window)
{
    return toHwnd(window->winId());
}

QRect NativeWindowUtil::windowRect(HWND hwnd, HWND parent)
{
    RECT r;
    if (!hwnd || !GetWindowRect(hwnd, &r))
        return {};

    MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<POINT *>(&r), 2);

    return toQRect(r);
}

QRect NativeWindowUtil::clientRect(HWND hwnd)
{
    RECT r;
    if (!GetClientRect(hwnd, &r))
        return {};

    return toQRect(r);
}

QRect NativeWindowUtil::monitorRect(HWND hwnd)
{
    const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);

    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(monitor, &mi))
        return {};

    return toQRect(mi.rcMonitor);
}

QPoint NativeWindowUtil::toLogicalPos(const QPoint &pos)
{
    // Qt keeps a screen's top left in the device pixels and scales the rest from it
    const auto screens = QGuiApplication::screens();
    for (const QScreen *screen : screens) {
        const QRect rect = screen->geometry();
        const qreal dpr = screen->devicePixelRatio();

        if (QRect(rect.topLeft(), rect.size() * dpr).contains(pos)) {
            return rect.topLeft() + (pos - rect.topLeft()) / dpr;
        }
    }

    return pos;
}

QRect NativeWindowUtil::toLogicalRect(const QRect &rect)
{
    return QRect(toLogicalPos(rect.topLeft()), toLogicalPos(rect.bottomRight()));
}

void NativeWindowUtil::syncWidgetGeometry(QWidget *window)
{
    window->setGeometry(window->windowHandle()->geometry());
}

QSize NativeWindowUtil::smallIconSize(HWND hwnd)
{
    return iconSize(hwnd, SM_CXSMICON, SM_CYSMICON);
}

QSize NativeWindowUtil::largeIconSize(HWND hwnd)
{
    return iconSize(hwnd, SM_CXICON, SM_CYICON);
}

HWND NativeWindowUtil::taskbarHwnd()
{
    return FindWindowW(L"Shell_TrayWnd", nullptr);
}

HWND NativeWindowUtil::createMessageWindow(const wchar_t *className, WNDPROC windowProc)
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSW wc = {};
    if (!GetClassInfoW(instance, className, &wc)) {
        wc.lpfnWndProc = windowProc;
        wc.hInstance = instance;
        wc.lpszClassName = className;

        if (!RegisterClassW(&wc))
            return nullptr;
    }

    return CreateWindowExW(
            0, className, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
}

UINT NativeWindowUtil::taskbarCreatedMessage()
{
    static const UINT msg = RegisterWindowMessageW(L"TaskbarCreated");

    return msg;
}

bool NativeWindowUtil::allowTaskbarCreatedMessage(HWND hwnd)
{
    // From the Explorer to the elevated process
    return ChangeWindowMessageFilterEx(hwnd, taskbarCreatedMessage(), MSGFLT_ALLOW, nullptr);
}
