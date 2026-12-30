#include "paneldock.h"

#include <QAction>
#include <QCursor>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>

#include <form/controls/applinks.h>
#include <form/controls/clipcontainer.h>
#include <form/controls/controlutil.h>
#include <form/controls/formwindow.h>
#include <form/controls/menuutil.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/osutil.h>

#include "mainwindow.h"

using namespace Fort;

PanelDock::PanelDock(FormWindow *formWindow, QWidget *parent) :
    QDockWidget(parent), m_formWindow(formWindow)
{
    setupUi();

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &PanelDock::retranslateUi);
    retranslateUi();

    // By the window's ini group: the Main window's saved layout finds it by the name
    setObjectName(formWindow->iniGroup());

    const bool hidden = formWindow->isHidden();

    setWidget(formWindow);

    // QDockWidget shows its widget: a hidden window stays hidden till its showWindow(), which
    // emits aboutToShow()
    if (hidden) {
        formWindow->hide();
    }

    // The window's shortcuts work in its header too
    addActions(formWindow->actions());

    formWindow->installEventFilter(this);

    updateTitle();
}

void PanelDock::takeFormWindow()
{
    auto w = m_formWindow;

    w->removeEventFilter(this);

    const auto actions = w->actions();
    for (QAction *a : actions) {
        removeAction(a);
    }

    m_formWindow = nullptr;

    // Qt's QWidget::setParent() to a window keeps the old window's focus child when the
    // application has no focus widget: clear it (the window's or its header's in the title bar),
    // else the Main window keeps the deleted one and crashes on its next clearFocus()
    if (QWidget *focusWidget = this->focusWidget()) {
        focusWidget->clearFocus();
    }

    m_headerArea->takeWidget();
    w->restoreHeaderWidget();

    setWidget(nullptr);
    w->setParent(nullptr, Qt::Window);
}

void PanelDock::popupWindowMenu(const QPoint &globalPos)
{
    m_windowMenu->popup(globalPos);
}

bool PanelDock::event(QEvent *event)
{
    // A double click on the title bar doesn't float the dock
    if (event->type() == QEvent::MouseButtonDblClick)
        return true;

    const bool res = QDockWidget::event(event);

    // Dropped where it can't be placed: it stays floating
    if (event->type() == QEvent::MouseButtonRelease && isFloating()) {
        QMetaObject::invokeMethod(this, &PanelDock::onDroppedFloating, Qt::QueuedConnection);
    }

    return res;
}

bool PanelDock::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::WindowTitleChange: {
        updateTitle();
    } break;
    default:
        break;
    }

    return QDockWidget::eventFilter(watched, event);
}

void PanelDock::undockFormWindow()
{
    windowManager()->undockWindowByCode(m_formWindow->windowCode());
}

void PanelDock::showFormWindowHelp()
{
    OsUtil::openUserGuide(m_formWindow->helpSection());
}

void PanelDock::closeFormWindow()
{
    windowManager()->closeWindowByCode(m_formWindow->windowCode());
}

void PanelDock::onDroppedFloating()
{
    if (!isFloating())
        return;

    auto windowManager = Fort::windowManager();

    // Dropped over the Main window: back to its place
    if (windowManager->mainWindow()->frameGeometry().contains(QCursor::pos())) {
        setFloating(false);
        return;
    }

    // Dropped outside the Main window: a window at the drop place
    windowManager->undockWindowByCode(m_formWindow->windowCode(), pos());
}

void PanelDock::retranslateUi()
{
    m_btClose->setToolTip(tr("Close"));

    m_actUndock->setText(tr("Undock from My Fort"));
    m_actHelp->setText(tr("Help"));
    m_actClose->setText(tr("Close"));
}

void PanelDock::setupUi()
{
    // Floatable while dragged only: a dock dropped outside the Main window becomes a regular window
    setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    setupWindowMenu();

    setTitleBarWidget(setupTitleBar());
}

void PanelDock::setupWindowMenu()
{
    m_windowMenu = MenuUtil::createMenu(this);
    m_windowMenu->setObjectName("windowMenu");

    m_actUndock = m_windowMenu->addAction(QString());
    m_actUndock->setObjectName("actUndock");

    m_windowMenu->addSeparator();

    m_actHelp = m_windowMenu->addAction(
            IconCache::icon(AppLinks::iconPath(AppLinks::LinkHelp)), QString());
    m_actHelp->setObjectName("actHelp");

    m_actClose = m_windowMenu->addAction(IconUtil::closeIcon(), QString());
    m_actClose->setObjectName("actClose");

    connect(m_actUndock, &QAction::triggered, this, &PanelDock::undockFormWindow);
    connect(m_actHelp, &QAction::triggered, this, &PanelDock::showFormWindowHelp);
    connect(m_actClose, &QAction::triggered, this, &PanelDock::closeFormWindow);
}

QWidget *PanelDock::setupTitleBar()
{
    m_iconLabel = ControlUtil::createLabel();
    m_iconLabel->setPixmap(IconCache::pixmap(m_formWindow->windowIconPath(), 16));

    m_titleLabel = ControlUtil::createLabel();

    m_headerArea = new ClipContainer();
    m_headerArea->setWidget(m_formWindow->takeHeaderWidget());

    m_btClose = ControlUtil::createCloseButton([this] { closeFormWindow(); });
    m_btClose->setObjectName("btClose");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_iconLabel, m_titleLabel,
            ControlUtil::createVSeparator(), m_headerArea, m_btClose });
    layout->setContentsMargins(6, 2, 6, 2);

    auto w = new QWidget();
    w->setLayout(layout);

    w->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(w, &QWidget::customContextMenuRequested, this,
            [=, this](const QPoint &pos) { popupWindowMenu(w->mapToGlobal(pos)); });

    return w;
}

void PanelDock::updateTitle()
{
    if (!m_formWindow)
        return;

    const QString title = m_formWindow->windowTitle();

    setWindowTitle(title);

    m_titleLabel->setText(title);
}
