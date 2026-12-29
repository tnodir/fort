#include "setupfiltermodepage.h"

#include <QButtonGroup>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <form/controls/controlutil.h>
#include <form/controls/labelspincombo.h>
#include <form/opt/optionscontroller.h>
#include <form/opt/pages/optionspage.h>
#include <fortglobal.h>
#include <util/iconcache.h>

SetupFilterModePage::SetupFilterModePage(OptionsController *ctrl, QWidget *parent) :
    SetupBasePage(ctrl, parent)
{
    setupUi();
}

QString SetupFilterModePage::title() const
{
    return tr("Filter Mode");
}

QString SetupFilterModePage::summaryText() const
{
    return tr("The Filter Mode decides about the programs, which are not in the Programs list "
              "yet.");
}

QString SetupFilterModePage::descriptionText() const
{
    return tr("It can be changed at any time by the tray icon's menu or in the Options.");
}

void SetupFilterModePage::onAboutToSave()
{
    saveFilterMode();
    saveAutoLearnSeconds();
}

void SetupFilterModePage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    const QStringList names = FirewallConf::filterModeNames();

    const int n = m_btgModes->buttons().size();
    for (int i = 0; i < n; ++i) {
        m_btgModes->button(i)->setText(names.at(i));
    }

    OptionsPage::retranslateAutoLearnSeconds(m_lscAutoLearnSeconds);
}

void SetupFilterModePage::setupUi()
{
    // Filter Modes
    auto modesLayout = setupModesLayout();

    // Auto-Learn's duration
    setupAutoLearnSeconds();

    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    layout->addLayout(modesLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_lscAutoLearnSeconds);

    setupPageLayout(layout);
}

QLayout *SetupFilterModePage::setupModesLayout()
{
    m_btgModes = new QButtonGroup(this);
    m_btgModes->setExclusive(true);

    auto layout = new QVBoxLayout();

    const QStringList iconPaths = FirewallConf::filterModeIconPaths();

    for (int i = 0; i < iconPaths.size(); ++i) {
        auto button = new QRadioButton();
        button->setObjectName(QString("rbMode%1").arg(i));
        button->setIcon(IconCache::icon(iconPaths.at(i)));

        m_btgModes->addButton(button, i);

        addWidgetWithHint(layout, button);
    }

    m_btgModes->button(conf().filterMode())->setChecked(true);

    return layout;
}

void SetupFilterModePage::setupAutoLearnSeconds()
{
    m_lscAutoLearnSeconds = OptionsPage::createTimedOption(
            ini().autoLearnSeconds(), [&](int /*value*/) { m_autoLearnSecondsEdited = true; });
    m_lscAutoLearnSeconds->setObjectName("lscAutoLearnSeconds");
}

void SetupFilterModePage::saveFilterMode()
{
    const auto mode = FirewallConf::FilterMode(m_btgModes->checkedId());

    if (mode == Fort::conf().filterMode())
        return;

    conf().setFilterMode(mode);
    ctrl()->setFlagsEdited(FirewallConf::FlagFilterMode);
}

void SetupFilterModePage::saveAutoLearnSeconds()
{
    // The shown default duration of the initial Auto-Learn may be over already: it isn't of the
    // next ones, unless chosen
    if (conf().filterMode() != FirewallConf::ModeAutoLearn && !m_autoLearnSecondsEdited)
        return;

    iniValueSetter(&IniOptions::autoLearnSeconds, &IniOptions::setAutoLearnSeconds)(
            m_lscAutoLearnSeconds->spinBox()->value());
}

QStringList SetupFilterModePage::hintTexts() const
{
    // Sync with enum FilterMode
    return {
        tr("Allow the new programs and add them to the list: start the programs you use, while it "
           "lasts. Then the Filter Mode switches to \"Ask to Connect\"."),
        tr("Pause the connections of a new program and ask you whether to allow it."),
        tr("Block the new programs without asking: allow the needed ones in the Programs window."),
        tr("Allow the new programs without asking: only the ones blocked by you are blocked."),
        tr("Leave the new programs to the other firewalls, e.g. Windows Defender Firewall, and "
           "don't add them to the list."),
    };
}
