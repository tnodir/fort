#include "setupstatisticspage.h"

#include <QCheckBox>
#include <QVBoxLayout>

#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>

SetupStatisticsPage::SetupStatisticsPage(OptionsController *ctrl, QWidget *parent) :
    SetupBasePage(ctrl, parent)
{
    setupUi();
}

QString SetupStatisticsPage::title() const
{
    return tr("Statistics");
}

QString SetupStatisticsPage::summaryText() const
{
    return tr("Fort Firewall can collect the programs' traffic and connections to show them "
              "later. The data stays on this computer.");
}

QString SetupStatisticsPage::descriptionText() const
{
    return tr("The time of its keeping is in the Statistics tab of the Options.");
}

void SetupStatisticsPage::onAboutToSave()
{
    saveLogFlags();
    saveHistEnabled();
}

void SetupStatisticsPage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    m_cbLogStat->setText(tr("Collect Traffic Statistics"));
    m_cbLogBlockedConn->setText(tr("Collect blocked connections"));
    m_cbHistEnabled->setText(tr("Collect history of connections"));
}

void SetupStatisticsPage::setupUi()
{
    m_cbLogStat = ControlUtil::createCheckBox();
    m_cbLogStat->setObjectName("cbLogStat");
    m_cbLogStat->setChecked(conf().logStat());

    m_cbLogBlockedConn = ControlUtil::createCheckBox();
    m_cbLogBlockedConn->setObjectName("cbLogBlockedConn");
    m_cbLogBlockedConn->setChecked(conf().logBlockedConn());

    m_cbHistEnabled = ControlUtil::createCheckBox();
    m_cbHistEnabled->setObjectName("cbHistEnabled");
    m_cbHistEnabled->setChecked(ini().histEnabled());

    // Sync with hintTexts()
    auto layout = new QVBoxLayout();
    addWidgetWithHint(layout, m_cbLogStat);
    addWidgetWithHint(layout, m_cbLogBlockedConn);
    addWidgetWithHint(layout, m_cbHistEnabled);

    setupPageLayout(layout);
}

void SetupStatisticsPage::saveLogFlags()
{
    const bool logStat = m_cbLogStat->isChecked();
    const bool logBlockedConn = m_cbLogBlockedConn->isChecked();

    if (logStat == Fort::conf().logStat() && logBlockedConn == Fort::conf().logBlockedConn())
        return;

    conf().setLogStat(logStat);
    conf().setLogBlockedConn(logBlockedConn);
    ctrl()->setFlagsEdited();
}

void SetupStatisticsPage::saveHistEnabled()
{
    const bool enabled = m_cbHistEnabled->isChecked();

    if (enabled == Fort::ini().histEnabled())
        return;

    ini().setHistEnabled(enabled);
    ctrl()->setIniEdited();
}

QStringList SetupStatisticsPage::hintTexts() const
{
    // Sync with setupUi()
    return {
        tr("The programs' traffic by hours, days and months: it's shown in the Traffic window."),
        tr("The Connections window shows what was blocked and why."),
        tr("The allowed connections with their traffic, kept after they are closed: by default "
           "%1 days, and the hosts' traffic %2 days.\n"
           "With the Windows Service installed, the other users of this computer can read them.")
                .arg(QString::number(DEFAULT_HIST_CONN_KEEP_DAYS),
                        QString::number(DEFAULT_HIST_TRAF_KEEP_DAYS)),
    };
}
