#include "windowmanagerfake.h"

#include <QLoggingCategory>

#include <fortglobal.h>
#include <fortsettings.h>

using namespace Fort;

namespace {
const QLoggingCategory LC("rpc.window");
}

WindowManagerFake::WindowManagerFake(QObject *parent) : WindowManager(parent) { }

bool WindowManagerFake::exposeMainWindow()
{
    return false;
}

bool WindowManagerFake::showProgramEditForm(const QString & /*appPath*/)
{
    return false;
}

bool WindowManagerFake::setWindowVisibleByCode(
        WindowCode /*code*/, const QVariant & /*visibleOrSwitch*/, bool /*activate*/)
{
    return false;
}

bool WindowManagerFake::checkPassword(WindowCode /*code*/)
{
    return !settings()->hasPassword();
}

bool WindowManagerFake::confirmCommand(const QString & /*commandText*/)
{
    return false;
}

void WindowManagerFake::showErrorBox(
        const QString &text, const QString &title, QWidget * /*parent*/)
{
    qCWarning(LC) << title << ":" << text;
}

void WindowManagerFake::showInfoBox(const QString &text, const QString &title, QWidget * /*parent*/)
{
    qCDebug(LC) << title << ":" << text;
}
