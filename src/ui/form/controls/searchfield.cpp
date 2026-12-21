#include "searchfield.h"

#include <QContextMenuEvent>
#include <QEvent>
#include <QMenu>

#include "controlutil.h"

SearchField::SearchField(QWidget *parent) : QLineEdit(parent)
{
    setupUi();
    retranslateUi();
}

void SearchField::changeEvent(QEvent *e)
{
    QLineEdit::changeEvent(e);

    if (e->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
}

void SearchField::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *menu = createStandardContextMenu();
    ControlUtil::deleteOnClose(menu);

    menu->addSeparator();

    addRegexpActions(menu->addMenu(tr("Regular expression")));

    menu->popup(e->globalPos());
}

void SearchField::setupUi()
{
    setObjectName("editSearch");
    setClearButtonEnabled(true);
    setMaxLength(200);
    setMinimumWidth(60);
    setMaximumWidth(200);
}

void SearchField::retranslateUi()
{
    setPlaceholderText(tr("Search"));

    setToolTip(tr("Search by the words in any order.") + "\n\n"
            + tr("Start the text with \"/\" to search by a regular expression,"
                 " case-insensitive, e.g. \"/^windows\".\n"
                 "Its fragments are in the context menu."));
}

void SearchField::addRegexpActions(QMenu *menu)
{
    const struct
    {
        const char *text;
        const char *fragment;
    } items[] = {
        { QT_TR_NOOP("Start of text"), "^" },
        { QT_TR_NOOP("End of text"), "$" },
        { QT_TR_NOOP("Any characters"), ".*" },
        { QT_TR_NOOP("Or"), "|" },
        { QT_TR_NOOP("Path separator"), "\\\\" },
    };

    for (const auto &item : items) {
        const QString fragment = item.fragment;

        auto a = menu->addAction(tr(item.text) + '\t' + fragment);

        connect(a, &QAction::triggered, this, [=, this] { insertRegexpFragment(fragment); });
    }
}

// The search by a regular expression starts with "/"
void SearchField::insertRegexpFragment(const QString &fragment)
{
    // Keep the fragment after the leading "/"
    const bool isBeforeSlash = (cursorPosition() == 0 && text().startsWith('/'));
    if (isBeforeSlash && !hasSelectedText()) {
        setCursorPosition(1);
    }

    insert(fragment);

    if (text().startsWith('/'))
        return;

    const int pos = cursorPosition();

    setCursorPosition(0);
    insert("/");
    setCursorPosition(pos + 1);
}
