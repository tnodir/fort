#include "setupschedulepage.h"

#include <QCheckBox>
#include <QVBoxLayout>

#include <conf/inioptions.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>
#include <task/taskinfo.h>
#include <task/tasklistmodel.h>
#include <task/taskmanager.h>

using namespace Fort;

namespace {

// Sync with hintTexts()
const QList<TaskInfo::TaskType> setupTaskTypes = {
    TaskInfo::UpdateChecker,
    TaskInfo::ZoneDownloader,
    TaskInfo::CountryDownloader,
};

}

SetupSchedulePage::SetupSchedulePage(OptionsController *ctrl, QWidget *parent) :
    SetupBasePage(ctrl, parent)
{
    setupUi();
}

QString SetupSchedulePage::title() const
{
    return tr("Schedule");
}

QString SetupSchedulePage::summaryText() const
{
    return tr("Fort Firewall can download the fresh data by itself on a schedule.");
}

QString SetupSchedulePage::descriptionText() const
{
    return tr("The tasks' intervals are in the Schedule tab of the Options.");
}

void SetupSchedulePage::enableZoneDownloader()
{
    m_cbTasks.at(setupTaskTypes.indexOf(TaskInfo::ZoneDownloader))->setChecked(true);
}

void SetupSchedulePage::onAboutToSave()
{
    TaskListModel model(taskManager());
    bool edited = false;

    for (int i = 0; i < setupTaskTypes.size(); ++i) {
        auto &task = model.taskRowAt(setupTaskTypes.at(i));
        const bool enabled = m_cbTasks.at(i)->isChecked();

        edited |= (task.enabled() != enabled);

        task.setEnabled(enabled);
    }

    if (!edited)
        return;

    ini().setTaskInfoList(model.toVariant());
    ctrl()->setTaskEdited();
}

void SetupSchedulePage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    for (int i = 0; i < m_cbTasks.size(); ++i) {
        m_cbTasks.at(i)->setText(TaskInfo::title(setupTaskTypes.at(i)));
    }
}

void SetupSchedulePage::setupUi()
{
    auto layout = new QVBoxLayout();

    for (const TaskInfo::TaskType type : setupTaskTypes) {
        auto checkBox = ControlUtil::createCheckBox();
        checkBox->setObjectName("cb" + TaskInfo::typeToString(type));
        checkBox->setChecked(taskManager()->taskInfoAt(type)->enabled());

        m_cbTasks.append(checkBox);

        addWidgetWithHint(layout, checkBox);
    }

    setupPageLayout(layout);
}

QStringList SetupSchedulePage::hintTexts() const
{
    // Sync with setupTaskTypes
    return {
        tr("Checks for a new version of Fort Firewall and notifies you about it."),
        tr("Downloads the address lists of the enabled Zones. It's needed only if you use the "
           "Zones, e.g. to block the addresses of a list."),
        tr("Downloads the database of the countries' IP addresses: the countries are shown in the "
           "Connections window and can be used in the rules."),
    };
}
