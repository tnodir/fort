#include "zoneswindow.h"

#include <QBoxLayout>
#include <QHeaderView>
#include <QToolButton>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/zonelistmodel.h>
#include <task/taskinfozonedownloader.h>
#include <task/taskmanager.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>

#include "zoneeditdialog.h"
#include "zonescontroller.h"

using namespace Fort;

namespace {

inline constexpr int ZONES_HEADER_VERSION = 3;

QString zoneTextFilePath(const QString &zoneName)
{
    return FileUtil::pathSlash(FileUtil::documentsLocation()) + FileUtil::validFileName(zoneName)
            + ".txt";
}

}

ZonesWindow::ZonesWindow(QWidget *parent) :
    ListWindow(new ZonesController(), zoneListModel(), parent)
{
    setupHeader();
    setupTableZonesHeader();

    // Actions on zones table's current changed
    setupTableZonesChanged();

    initialize();

    // Size
    this->setMinimumSize(500, 400);

    setupFormWindow(iniUser());
}

QString ZonesWindow::iniGroup() const
{
    return IniUser::zoneWindowGroup();
}

ZonesController *ZonesWindow::ctrl() const
{
    return static_cast<ZonesController *>(ListWindow::ctrl());
}

void ZonesWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setZonesHeader(header->saveState());
    iniUser.setZonesHeaderVersion(ZONES_HEADER_VERSION);

    confManager()->saveIniUser();
}

void ZonesWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(900, 400));

    if (iniUser.zonesHeaderVersion() == ZONES_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.zonesHeader());
    }
}

int ZonesWindow::listMaxCount() const
{
    return ConfUtil::zoneMaxCount();
}

QString ZonesWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected zone?");
}

void ZonesWindow::addNewItem()
{
    openZoneEditForm({});
}

void ZonesWindow::editItem(int row)
{
    const auto &zoneRow = zoneListModel()->zoneRowAt(row);

    openZoneEditForm(zoneRow);
}

void ZonesWindow::deleteItem(int row)
{
    const auto &zoneRow = zoneListModel()->zoneRowAt(row);
    if (zoneRow.isNull())
        return;

    ctrl()->deleteZone(zoneRow.zoneId);
}

void ZonesWindow::retranslateUi()
{
    ListWindow::retranslateUi();

    m_btSaveAsText->setText(tr("Save As Text"));
    m_btUpdateZones->setText(tr("Update Zones"));
}

void ZonesWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Zones"));
}

void ZonesWindow::setupHeader()
{
    // Save As Text
    setupSaveAsText();

    // Run Task
    setupTaskRun();

    auto layout = headerLayout();
    layout->insertWidget(1, ControlUtil::createVSeparator());
    layout->insertWidget(2, m_btSaveAsText);
    layout->insertWidget(3, ControlUtil::createVSeparator());
    layout->insertWidget(4, m_btUpdateZones);
}

void ZonesWindow::setupSaveAsText()
{
    m_btSaveAsText =
            ControlUtil::createFlatToolButton(":/icons/save_as.png", [&] { saveZoneAsText(); });
    m_btSaveAsText->setObjectName("btSaveAsText");
}

void ZonesWindow::setupTaskRun()
{
    m_btUpdateZones =
            ControlUtil::createFlatToolButton(":/icons/play.png", [&] { downloadZones(); });
    m_btUpdateZones->setObjectName("btUpdateZones");
}

void ZonesWindow::setupTableZonesHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(0, QHeaderView::Interactive);
    header->setSectionResizeMode(1, QHeaderView::Interactive);
    header->setSectionResizeMode(2, QHeaderView::Interactive);
    header->setSectionResizeMode(3, QHeaderView::Stretch);
    header->setSectionResizeMode(4, QHeaderView::Stretch);

    header->resizeSection(0, 250);
    header->resizeSection(1, 350);
    header->resizeSection(2, 90);
}

void ZonesWindow::setupTableZonesChanged()
{
    const auto refreshTableZonesChanged = [&] {
        const bool zoneSelected = (listCurrentIndex() >= 0);
        m_btSaveAsText->setEnabled(zoneSelected);
    };

    refreshTableZonesChanged();

    connect(listView(), &TableView::currentIndexChanged, this, refreshTableZonesChanged);
}

void ZonesWindow::openZoneEditForm(const Zone &zone)
{
    if (!m_formZoneEdit) {
        m_formZoneEdit = new ZoneEditDialog(ctrl(), this);

        connect(m_formZoneEdit, &ZoneEditDialog::sourceSaved, this, &ZonesWindow::updateZone);
    }

    m_formZoneEdit->initialize(zone);

    WidgetWindow::showWidget(m_formZoneEdit);
}

void ZonesWindow::saveZoneAsText()
{
    const int zoneIndex = listCurrentIndex();
    const auto &zoneRow = zoneListModel()->zoneRowAt(zoneIndex);
    if (zoneRow.isNull())
        return;

    const auto filePath = DialogUtil::getSaveFileName(m_btSaveAsText->text(),
            zoneTextFilePath(zoneRow.zoneName), tr("Text files (*.txt);;All files (*.*)"));
    if (filePath.isEmpty())
        return;

    if (!taskManager()->taskInfoZoneDownloader()->saveZoneAsText(filePath, zoneIndex)) {
        windowManager()->showErrorBox(tr("Cannot save Zone addresses as text file"));
    }
}

void ZonesWindow::updateZone(const Zone &zone)
{
    const quint32 zonesMask = Zone::zoneBit(zone.zoneId);
    const auto runZone = [zonesMask] { taskManager()->runZonesTask(zonesMask); };

    if (taskManager()->taskInfoZoneDownloader()->isZoneLocal(zone)) {
        runZone();
        return;
    }

    windowManager()->showConfirmBox(this, runZone, tr("Download the Zone?"));
}

void ZonesWindow::downloadZones()
{
    taskManager()->runTask(TaskInfo::ZoneDownloader);
}
