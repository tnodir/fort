#include "scenarioinfo.h"

#include <QHBoxLayout>
#include <QLabel>

#include <fortglobal.h>
#include <model/scenariolistmodel.h>

#include "controlutil.h"

using namespace Fort;

ScenarioInfo::ScenarioInfo(QWidget *parent) : QWidget(parent)
{
    setupUi();
    setupController();
}

void ScenarioInfo::setInfoText(const QString &text)
{
    m_infoText = text;

    updateInfo();
}

void ScenarioInfo::setupUi()
{
    auto icon = ControlUtil::createIconLabel(":/icons/luggage_brown.png", QSize(16, 16));

    m_label = ControlUtil::createLabel();
    m_label->setObjectName("labelScenarioInfo");
    m_label->setTextFormat(Qt::PlainText);
    m_label->setWordWrap(true);

    auto layout = ControlUtil::createHLayoutByWidgets({ icon, m_label }, /*margin=*/0);
    this->setLayout(layout);

    // Shown by updateInfo() with its parent: a parentless widget shown is a window
    this->hide();
}

void ScenarioInfo::setupController()
{
    connect(scenarioListModel(), &ScenarioListModel::modelReset, this, &ScenarioInfo::updateInfo);
    connect(scenarioListModel(), &ScenarioListModel::dataChanged, this, &ScenarioInfo::updateInfo);
}

void ScenarioInfo::updateInfo()
{
    const QString scenarioName = scenarioListModel()->activeScenarioName();

    const bool isInfoVisible = !m_infoText.isEmpty() && !scenarioName.isEmpty();

    m_label->setText(isInfoVisible ? m_infoText.arg(scenarioName) : QString());

    this->setVisible(isInfoVisible);
}
