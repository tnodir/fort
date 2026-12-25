#include "apppendingconnswindow.h"

#include <QAction>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QToolButton>

#include <form/controls/controlutil.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/apppendingconnsearchmodel.h>
#include <user/iniuser.h>

#include "allowprocessbutton.h"
#include "connectionscontroller.h"

using namespace Fort;

namespace {

// The icon only button's name and tool tip
void setIconButtonText(QAbstractButton *bt, const QString &text)
{
    bt->setText(text);
    bt->setToolTip(text);
}

}

AppPendingConnsWindow::AppPendingConnsWindow(const App &app, QWidget *parent) :
    AppPendingConnsWindow(app, parent, Qt::Window)
{
    setupWindow();
}

AppPendingConnsWindow::AppPendingConnsWindow(const App &app, QWidget *parent, Qt::WindowFlags f) :
    AppConnsWindow(new AppPendingConnSearchModel(), app, parent, f)
{
    setupUi();
    setupController();
}

AppPendingConnSearchModel *AppPendingConnsWindow::pendingConnListModel() const
{
    return static_cast<AppPendingConnSearchModel *>(connListModel());
}

QString AppPendingConnsWindow::iniGroup() const
{
    return IniUser::progPendingConnWindowGroup();
}

void AppPendingConnsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Paused Connections"));
}

void AppPendingConnsWindow::setupController()
{
    connect(ctrl(), &ConnectionsController::retranslateUi, this,
            &AppPendingConnsWindow::retranslateUi);
}

void AppPendingConnsWindow::retranslateUi()
{
    setIconButtonText(m_btAllow, tr("Allow once"));
    m_btAllowProcess->retranslateUi();
    setIconButtonText(m_btBlock, tr("Block once"));
    setIconButtonText(m_btContinue, tr("Continue"));
    m_btContinue->setToolTip(
            tr("Continue by the current rules: the still paused ones are blocked"));
}

void AppPendingConnsWindow::setupUi()
{
    // Allow, Allow Process, Block & Continue
    setupDecideButtons();

    // Add Filter
    auto btAddFilter = ControlUtil::createIconToolButton(QString());
    btAddFilter->setDefaultAction(addFilterAction());
    addFilterAction()->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_F));

    // After the hidden program's name
    hideAppName();

    // The paused connections are decided, not cleared
    hideClearAll();

    // The pending connections are blocked and not terminated yet
    hideFilter();

    // The pending connections are listed regardless of the log flags
    hideLogConnIcons();

    auto layout = headerLayout();
    layout->insertWidget(2, m_btAllow);
    layout->insertWidget(3, m_btAllowProcess);
    layout->insertWidget(4, m_btBlock);
    layout->insertWidget(5, m_btContinue);
    layout->insertWidget(6, btAddFilter);
    layout->insertWidget(7, ControlUtil::createVSeparator());

    // The selected row stays in view, when the new rows are added
    hideAutoScroll();

    setupConnsChanged();
}

void AppPendingConnsWindow::setupDecideButtons()
{
    m_btAllow = ControlUtil::createIconToolButton(
            ":/icons/accept.png", [&] { decideConns(PendingConnManager::ConnAllow); });
    m_btAllow->setObjectName("btAllow");
    m_btAllow->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_A));

    setupAllowProcessButton();

    m_btBlock = ControlUtil::createIconToolButton(
            ":/icons/deny.png", [&] { decideConns(PendingConnManager::ConnBlock); });
    m_btBlock->setObjectName("btBlock");
    m_btBlock->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_B));

    m_btContinue = ControlUtil::createIconToolButton(":/icons/arrow_refresh_small.png",
            [&] { decideConns(PendingConnManager::ConnContinue); });
    m_btContinue->setObjectName("btContinue");
    m_btContinue->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_C));
}

void AppPendingConnsWindow::setupAllowProcessButton()
{
    m_btAllowProcess = new AllowProcessButton();
    m_btAllowProcess->setObjectName("btAllowProcess");
    m_btAllowProcess->setToolButtonStyle(Qt::ToolButtonIconOnly);
    ControlUtil::setToolButtonFlat(m_btAllowProcess);

    connect(m_btAllowProcess, &AllowProcessButton::allowRequested, this,
            &AppPendingConnsWindow::allowProcesses);

    m_btAllowProcess->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_P));
}

void AppPendingConnsWindow::setupConnsChanged()
{
    updateDecideButtons();

    connect(connListView(), &TableView::currentIndexChanged, this,
            &AppPendingConnsWindow::updateDecideButtons);
    connect(connListView()->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &AppPendingConnsWindow::updateDecideButtons);
    connect(connListModel(), &QAbstractItemModel::modelReset, this,
            &AppPendingConnsWindow::updateDecideButtons);
    // The connections are no longer pending
    connect(connListModel(), &QAbstractItemModel::dataChanged, this,
            &AppPendingConnsWindow::updateDecideButtons);
}

void AppPendingConnsWindow::updateDecideButtons()
{
    const bool hasOutbound = !selectedConnIds(/*outboundOnly=*/true).isEmpty();
    const bool hasSelected = !selectedConnIds().isEmpty();

    m_btAllow->setEnabled(hasOutbound);
    m_btAllowProcess->setEnabled(hasSelected);
    m_btBlock->setEnabled(hasOutbound);
    m_btContinue->setEnabled(hasSelected);
}

void AppPendingConnsWindow::decideConns(PendingConnManager::ConnDecision decision)
{
    // The inbound connection is decided by the filters only: continued
    const bool outboundOnly = (decision != PendingConnManager::ConnContinue);

    pendingConnManager()->decideConns(selectedConnIds(outboundOnly), decision);
}

void AppPendingConnsWindow::allowProcesses(quint32 seconds)
{
    const auto processIds = selectedProcessIds();

    for (const quint32 processId : processIds) {
        pendingConnManager()->allowProcess(processId, seconds);
    }
}

QVector<qint64> AppPendingConnsWindow::selectedConnIds(bool outboundOnly) const
{
    QVector<qint64> connIds;

    walkSelectedPendingConns([&](const ConnRow &connRow) {
        if (outboundOnly && connRow.inbound)
            return;

        connIds.append(connRow.connId);
    });

    return connIds;
}

QVector<quint32> AppPendingConnsWindow::selectedProcessIds() const
{
    QVector<quint32> processIds;

    walkSelectedPendingConns([&](const ConnRow &connRow) {
        if (!processIds.contains(connRow.pid)) {
            processIds.append(connRow.pid);
        }
    });

    return processIds;
}

void AppPendingConnsWindow::walkSelectedPendingConns(
        const std::function<void(const ConnRow &connRow)> &func) const
{
    const auto model = pendingConnListModel();

    const auto rows = connListView()->selectedRows();
    for (const int row : rows) {
        // The no longer pending one is decided already
        const auto &connRow = model->connRowAt(row);
        if (connRow.isNull() || !model->isConnPending(row))
            continue;

        func(connRow);
    }
}
