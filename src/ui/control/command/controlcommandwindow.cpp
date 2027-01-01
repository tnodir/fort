#include "controlcommandwindow.h"

#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "controlcommandutil.h"
#include "windowshow.h"

using namespace Fort;

namespace {

QStringList optionsTabNames()
{
    // Sync with enum OptMainPage::TabIndex
    return { "options", "interface", "addresses", "dns", "statistics", "schedule" };
}

// The tab's index by its name or index, -1 when invalid
int optionsTabIndex(const QString &text)
{
    const QStringList names = optionsTabNames();

    bool ok = false;
    const int index = text.toInt(&ok);
    if (!ok)
        return names.indexOf(text);

    return (index < names.size()) ? index : -1;
}

bool showWindowTab(ProcessCommandResult &r, const WindowShow &windowShow, const QString &tabText)
{
    if (windowShow.code != WindowOptions) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "The window has no tabs");
    }

    const int tabIndex = optionsTabIndex(tabText);
    if (tabIndex < 0) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid <tab>: " + tabText);
    }

    return ControlCommandUtil::checkActionResult(
            r, windowManager()->showOptionsWindowTab(tabIndex), "Cannot show the window");
}

const WindowShow *argWindowShow(const QVariantList &args)
{
    return WindowShow::byName(args.value(1).toString());
}

}

ControlCommandHelp ControlCommandWindow::help() const
{
    return {
        .summary = "Show a window",
        .usages = { "window show <name> [<tab>]" },
        .notes = { "<name>: " + WindowShow::namesText(),
                "<tab> of options: " + optionsTabNames().join('|') + " or its index" },
    };
}

bool ControlCommandWindow::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() != "show" || args.size() < 2) {
        return setUsageResult(r);
    }

    if (!argWindowShow(args)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid <name>: " + args[1].toString());
    }

    return true;
}

bool ControlCommandWindow::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const WindowShow *windowShow = argWindowShow(p.args);

    if (p.args.size() > 2)
        return showWindowTab(r, *windowShow, p.args[2].toString());

    return ControlCommandUtil::checkActionResult(r,
            windowManager()->showWindowByCode(
                    windowShow->code, windowShow->activate, windowShow->expose),
            "Cannot show the window");
}

bool ControlCommandWindow::isAlwaysAllowed(const QVariantList &args) const
{
    const WindowShow *windowShow = argWindowShow(args);

    // The Main window is shown without the password
    return windowShow && windowShow->code == WindowMain;
}
