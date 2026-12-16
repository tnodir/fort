#include "grapheditdialog.h"

#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/menuutil.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/inigraph.h>
#include <user/iniuser.h>
#include <user/usersettings.h>
#include <util/iconutil.h>

#include "graph_types.h"
#include "graphoptionsarea.h"
#include "graphscontroller.h"

using namespace Fort;

GraphEditDialog::GraphEditDialog(GraphsController *ctrl, int graphId, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl), m_iniUser(userSettings())
{
    setupUi(graphId);
    setupController();

    retranslateUi();

    m_editName->setStartText(GraphTypes::graphName(iniGraph()));
    m_editName->setReadOnly(isMainGraph());
    m_editName->setFocus();
}

IniGraph &GraphEditDialog::iniGraph() const
{
    return m_graphOptions->iniGraph();
}

bool GraphEditDialog::isMainGraph() const
{
    return iniGraph().graphId() == 0;
}

void GraphEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Name:"));

    m_graphOptions->retranslateUi();

    m_btDefaults->setText(tr("Defaults"));
    MenuUtil::setActionTexts(m_btDefaults->menu()->actions(), GraphTypes::defaultsNames());
    m_btOk->setText(tr("OK"));
    m_btApply->setText(tr("Apply"));
    m_btApply->setShortcut(QKeySequence::Save); // setText() resets it by the text's mnemonic
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Graph"));
}

void GraphEditDialog::setupController()
{
    connect(ctrl(), &GraphsController::retranslateUi, this, &GraphEditDialog::retranslateUi);
}

void GraphEditDialog::setupUi(int graphId)
{
    // Name
    auto nameLayout = setupNameLayout();

    // Graph's Options
    m_graphOptions = new GraphOptionsArea(IniGraph(m_iniUser, graphId));

    connect(m_graphOptions, &GraphOptionsArea::edited, this, [&] { setEdited(); });

    // Defaults/OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(nameLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(ControlUtil::wrapToScrollArea(m_graphOptions), 1);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/action_log.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "traffic-graph");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->resize(800, 660);
    new DialogSizeKeeper(this, IniUser::graphEditDialogGroup());
}

QLayout *GraphEditDialog::setupNameLayout()
{
    auto layout = new QFormLayout();

    m_editName = new LineEdit();
    m_editName->setObjectName("editName");
    m_editName->setMaxLength(256);

    connect(m_editName, &QLineEdit::textEdited, this, [&] { setEdited(); });

    layout->addRow("Name:", m_editName);
    m_labelName = ControlUtil::formRowLabel(layout, m_editName);

    return layout;
}

QLayout *GraphEditDialog::setupButtons()
{
    // Defaults
    setupDefaultsButton();

    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] {
        if (save()) {
            this->close();
        }
    });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Apply
    m_btApply = ControlUtil::createButton(QString(), [&] {
        if (save()) {
            setEdited(false);
        }
    });
    m_btApply->setObjectName("btApply");
    m_btApply->setEnabled(false);

    // Cancel
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");
    connect(m_btCancel, &QAbstractButton::clicked, this, &QWidget::close);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_btDefaults);
    layout->addWidget(m_btOk, 1, Qt::AlignRight);
    layout->addWidget(m_btApply);
    layout->addWidget(m_btCancel);

    return layout;
}

void GraphEditDialog::setupDefaultsButton()
{
    auto menu = MenuUtil::createMenu(this);

    for (int i = 0; i < GraphDefaultsCount; ++i) {
        auto a = menu->addAction(QString());

        connect(a, &QAction::triggered, this, [this, i] {
            m_graphOptions->resetToDefaults(IniGraph::defaults(GraphDefaultsType(i)));
        });
    }

    m_btDefaults = ControlUtil::createButton(QString());
    m_btDefaults->setObjectName("btDefaults");
    m_btDefaults->setMenu(menu);
}

void GraphEditDialog::setEdited(bool edited)
{
    m_btApply->setEnabled(edited);
}

bool GraphEditDialog::save()
{
    auto &ini = iniGraph();

    if (!isMainGraph()) {
        if (m_editName->text().isEmpty()) {
            m_editName->setFocus();
            return false;
        }

        ini.setName(m_editName->text());
    }

    ctrl()->saveGraph(m_iniUser, ini.graphId());

    return true;
}
