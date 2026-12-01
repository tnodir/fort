#include "notifyicon.h"

#include <QCoreApplication>
#include <QIcon>
#include <QLoggingCategory>

#include <qt_windows.h>
#include <shellapi.h>
#include <windowsx.h>

#include <util/window/nativewindowutil.h>

namespace {

const QLoggingCategory LC("util.notifyIcon");

inline constexpr wchar_t messageWindowClass[] = L"FortFirewallNotifyIcon";

inline constexpr UINT iconMessage = WM_APP + 1;

template<int N>
void copyText(const QString &text, wchar_t (&target)[N])
{
    const int length = qMin(text.size(), N - 1);

    text.left(length).toWCharArray(target);
    target[length] = L'\0';
}

HICON createIcon(const QIcon &icon, const QSize &size)
{
    if (icon.isNull())
        return nullptr;

    return icon.pixmap(size, /*devicePixelRatio=*/1).toImage().toHICON();
}

bool isUserBusy()
{
    QUERY_USER_NOTIFICATION_STATE state;
    if (FAILED(SHQueryUserNotificationState(&state)))
        return false;

    switch (state) {
    case QUNS_NOT_PRESENT:
    case QUNS_BUSY:
    case QUNS_RUNNING_D3D_FULL_SCREEN:
    case QUNS_PRESENTATION_MODE:
        return true;
    default:
        return false;
    }
}

}

struct NotifyIconNative
{
    static LRESULT CALLBACK messageWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        auto icon = reinterpret_cast<NotifyIcon *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (icon) {
            if (msg == iconMessage) {
                icon->onIconMessage(
                        LOWORD(lParam), QPoint(GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)));
                return 0;
            }

            if (msg == NativeWindowUtil::taskbarCreatedMessage()) {
                icon->onTaskbarCreated();
                return 0;
            }

            switch (msg) {
            case WM_DPICHANGED:
            case WM_DISPLAYCHANGE: {
                icon->updateIconSize();
                return 0;
            }
            }
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static NOTIFYICONDATAW iconData(const NotifyIcon *icon, UINT flags)
    {
        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = icon->m_messageWindow;
        nid.uFlags = flags | NIF_GUID | (icon->m_showToolTip ? NIF_SHOWTIP : 0);
        nid.uCallbackMessage = iconMessage;
        nid.hIcon = icon->m_hicon;
        nid.guidItem = icon->m_guid;

        copyText(icon->m_toolTip, nid.szTip);

        return nid;
    }
};

NotifyIcon::NotifyIcon(const QUuid &baseGuid, QObject *parent) :
    QObject(parent),
    // Windows binds an icon's GUID to the executable's path
    m_guid(QUuid::createUuidV5(baseGuid, QCoreApplication::applicationFilePath().toLower()))
{
    setupMessageWindow();

    m_iconSize = NativeWindowUtil::smallIconSize(NativeWindowUtil::taskbarHwnd());
}

NotifyIcon::~NotifyIcon()
{
    hide();

    closeMessageWindow();

    if (m_hicon) {
        DestroyIcon(m_hicon);
    }
}

QRect NotifyIcon::geometry() const
{
    const QRect rect = nativeGeometry();
    if (rect.isNull())
        return {};

    return NativeWindowUtil::toLogicalRect(rect);
}

void NotifyIcon::setIcon(const QIcon &icon)
{
    m_icon = icon;

    updateNativeIcon();
}

void NotifyIcon::setToolTip(const QString &toolTip)
{
    m_toolTip = toolTip;

    if (m_visible) {
        modifyIcon(NIF_TIP);
    }
}

void NotifyIcon::setShowToolTip(bool v)
{
    if (m_showToolTip == v)
        return;

    m_showToolTip = v;

    if (m_visible) {
        modifyIcon(NIF_TIP);
    }
}

void NotifyIcon::showMessage(const QString &title, const QString &message, const QIcon &icon)
{
    if (!m_visible || isUserBusy())
        return;

    const HICON balloonIcon =
            createIcon(icon, NativeWindowUtil::largeIconSize(NativeWindowUtil::taskbarHwnd()));

    NOTIFYICONDATAW nid = NotifyIconNative::iconData(this, NIF_INFO);
    nid.dwInfoFlags =
            (balloonIcon ? (NIIF_USER | NIIF_LARGE_ICON) : NIIF_INFO) | NIIF_RESPECT_QUIET_TIME;
    nid.hBalloonIcon = balloonIcon;

    copyText(title, nid.szInfoTitle);
    // An empty text removes the balloon
    copyText(message.isEmpty() ? QStringLiteral(" ") : message, nid.szInfo);

    Shell_NotifyIconW(NIM_MODIFY, &nid);

    // The shell keeps its own copy
    if (balloonIcon) {
        DestroyIcon(balloonIcon);
    }
}

void NotifyIcon::show()
{
    if (m_visible)
        return;

    m_visible = true;

    addIcon();
}

void NotifyIcon::hide()
{
    if (!m_visible)
        return;

    m_visible = false;

    deleteIcon();
}

void NotifyIcon::setupMessageWindow()
{
    m_messageWindow = NativeWindowUtil::createMessageWindow(
            messageWindowClass, NotifyIconNative::messageWindowProc);

    if (!m_messageWindow) {
        qCWarning(LC) << "Message window error:" << GetLastError();
        return;
    }

    SetWindowLongPtrW(m_messageWindow, GWLP_USERDATA, LONG_PTR(this));

    if (!NativeWindowUtil::allowTaskbarCreatedMessage(m_messageWindow)) {
        qCWarning(LC) << "TaskbarCreated message error:" << GetLastError();
    }
}

void NotifyIcon::closeMessageWindow()
{
    if (m_messageWindow) {
        DestroyWindow(m_messageWindow);
        m_messageWindow = nullptr;
    }
}

void NotifyIcon::updateIconSize()
{
    const QSize size = NativeWindowUtil::smallIconSize(NativeWindowUtil::taskbarHwnd());
    if (m_iconSize == size)
        return;

    m_iconSize = size;

    updateNativeIcon();
}

void NotifyIcon::updateNativeIcon()
{
    const HICON oldIcon = m_hicon;

    m_hicon = createIcon(m_icon, m_iconSize);

    if (m_visible) {
        modifyIcon(NIF_ICON);
    }

    if (oldIcon) {
        DestroyIcon(oldIcon);
    }
}

void NotifyIcon::addIcon()
{
    NOTIFYICONDATAW nid = NotifyIconNative::iconData(this, NIF_MESSAGE | NIF_ICON | NIF_TIP);

    if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
        // A killed process's icon of the same GUID stays till the mouse moves over it
        deleteIcon();

        // Fails till the Explorer's start: added again by its TaskbarCreated message
        if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
            qCWarning(LC) << "Add error";
            return;
        }
    }

    nid.uVersion = NOTIFYICON_VERSION_4;

    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

void NotifyIcon::deleteIcon()
{
    NOTIFYICONDATAW nid = NotifyIconNative::iconData(this, 0);

    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void NotifyIcon::modifyIcon(quint32 flags)
{
    NOTIFYICONDATAW nid = NotifyIconNative::iconData(this, flags);

    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void NotifyIcon::onIconMessage(quint32 event, const QPoint &nativePos)
{
    switch (event) {
    case NIN_SELECT:
    case NIN_KEYSELECT: {
        onIconSelected(nativePos);
    } break;
    case WM_LBUTTONDBLCLK: {
        // Its button's release selects the icon again
        m_ignoreNextSelect = true;
        emitActivated(DoubleClick, nativePos);
    } break;
    case WM_MBUTTONUP: {
        emitActivated(MiddleClick, nativePos);
    } break;
    case WM_CONTEXTMENU: {
        emitActivated(Context, nativePos);
    } break;
    default: {
        onIconNotification(event);
    } break;
    }
}

void NotifyIcon::onIconNotification(quint32 event)
{
    switch (event) {
    case NIN_BALLOONUSERCLICK: {
        emit messageClicked();
    } break;
    case NIN_POPUPOPEN: {
        emit popupOpened();
    } break;
    case NIN_POPUPCLOSE: {
        emit popupClosed();
    } break;
    }
}

void NotifyIcon::onIconSelected(const QPoint &nativePos)
{
    if (m_ignoreNextSelect) {
        m_ignoreNextSelect = false;
        return;
    }

    emitActivated(Trigger, nativePos);
}

void NotifyIcon::emitActivated(NotifyIcon::ActivationReason reason, const QPoint &nativePos)
{
    // The event's point is the icon's anchor, not the cursor's one
    POINT cursorPos;
    const bool isCursorOnIcon =
            GetCursorPos(&cursorPos) && nativeGeometry().contains(QPoint(cursorPos.x, cursorPos.y));

    const QPoint pos = isCursorOnIcon ? QPoint(cursorPos.x, cursorPos.y) : nativePos;

    emit activated(reason, NativeWindowUtil::toLogicalPos(pos));
}

QRect NotifyIcon::nativeGeometry() const
{
    NOTIFYICONIDENTIFIER nii = {};
    nii.cbSize = sizeof(nii);
    nii.guidItem = m_guid;

    RECT rect;
    if (FAILED(Shell_NotifyIconGetRect(&nii, &rect)))
        return {};

    return QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

void NotifyIcon::onTaskbarCreated()
{
    // The new taskbar may have another DPI
    updateIconSize();

    if (m_visible) {
        addIcon();
    }
}
