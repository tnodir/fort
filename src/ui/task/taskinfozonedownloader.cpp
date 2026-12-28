#include "taskinfozonedownloader.h"

#include <QDir>
#include <QLoggingCategory>

#include <conf/confzonemanager.h>
#include <conf/zone.h>
#include <dns/hostzonesdb.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <model/zonelistmodel.h>
#include <model/zonesourcewrapper.h>
#include <model/zonetypewrapper.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/net/hostrange.h>

#include "taskmanager.h"
#include "taskzonedownloader.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("task.zoneDownloader");

}

TaskInfoZoneDownloader::TaskInfoZoneDownloader(TaskManager &taskManager) :
    TaskInfo(ZoneDownloader, taskManager)
{
}

TaskZoneDownloader *TaskInfoZoneDownloader::zoneDownloader() const
{
    return static_cast<TaskZoneDownloader *>(taskWorker());
}

void TaskInfoZoneDownloader::initialize()
{
    loadZones();
}

void TaskInfoZoneDownloader::runZones(quint32 zonesMask)
{
    // As TaskInfo::run(): the worker stays till the run's end, after its workFinished()
    if (taskWorker()) {
        addPendingZones(zonesMask);
        return;
    }

    m_runZonesMask = zonesMask;

    TaskInfo::run();
}

void TaskInfoZoneDownloader::run()
{
    runZones(allZonesMask);
}

void TaskInfoZoneDownloader::runRetry()
{
    if (taskWorker())
        return;

    m_retryRun = true;
    m_runZonesMask = m_failedZonesMask;

    TaskInfo::run();
}

bool TaskInfoZoneDownloader::processResult(bool /*success*/)
{
    // Some Zones may be updated by a failed run too
    if (m_zoneNames.isEmpty()) {
        qCDebug(LC) << "No updates";
        return false;
    }

    qCDebug(LC) << "Updated:" << m_zoneNames;

    emit taskManager()->zonesDownloaded(m_zoneNames);

    return true;
}

ZonesData TaskInfoZoneDownloader::loadZonesData() const
{
    ZonesData zones;

    TaskZoneDownloader worker;

    const int rowCount = zoneListModel()->rowCount();
    for (int zoneIndex = 0; zoneIndex < rowCount; ++zoneIndex) {
        setupTaskWorkerByZone(&worker, zoneListModel()->zoneRowAt(zoneIndex));

        insertZoneId(zones.zonesMask, worker.zoneId());

        if (worker.isHosts()) {
            insertZoneId(zones.hostsMask, worker.zoneId());
        }

        if (worker.loadAddresses()) {
            addZoneData(zones, worker);
        }
    }

    return zones;
}

HostZonesSource TaskInfoZoneDownloader::hostZonesSource() const
{
    HostZonesSource source;

    TaskZoneDownloader worker;

    const int rowCount = zoneListModel()->rowCount();
    for (int zoneIndex = 0; zoneIndex < rowCount; ++zoneIndex) {
        setupTaskWorkerByZone(&worker, zoneListModel()->zoneRowAt(zoneIndex));

        if (!worker.isHosts())
            continue;

        insertZoneId(source.hostsMask, worker.zoneId());

        if (worker.zoneEnabled()) {
            insertZoneId(source.enabledMask, worker.zoneId());
        }

        source.zones.append({
                .subdomains = worker.hostSubdomains(),
                .zoneId = worker.zoneId(),
                .binChecksum = worker.binChecksum(),
                .cacheFilePath = worker.cacheFileBinPath(),
        });
    }

    return source;
}

bool TaskInfoZoneDownloader::isZoneLocal(const Zone &zone) const
{
    return TaskZoneDownloader::isLocalUrl(zoneUrl(zone));
}

bool TaskInfoZoneDownloader::isInlineZone(const Zone &zone) const
{
    return zoneUrl(zone).isEmpty();
}

bool TaskInfoZoneDownloader::loadZoneText(const Zone &zone, QString &text) const
{
    if (isInlineZone(zone)) {
        text = zone.textInline;
        return true;
    }

    TaskZoneDownloader worker;

    setupTaskWorkerByZone(&worker, zone);

    return worker.loadAddressesText(text);
}

bool TaskInfoZoneDownloader::syncHostZone(
        HostZonesDb &db, const HostZoneSource &zone, HostRange &hostRange)
{
    const int zoneId = zone.zoneId;

    if (db.isZoneActual(zoneId, zone.binChecksum, zone.subdomains))
        return false;

    if (!FileUtil::fileExists(zone.cacheFilePath)) {
        return db.removeZone(zoneId);
    }

    // The file being rewritten by the Zone's download: its update syncs it again
    if (!TaskZoneDownloader::loadHosts(
                zone.cacheFilePath, zone.binChecksum, zone.subdomains, hostRange))
        return false;

    return db.setZone(zoneId, zone.binChecksum, hostRange);
}

bool TaskInfoZoneDownloader::saveZoneAsText(const QString &filePath, int zoneIndex) const
{
    TaskZoneDownloader worker;

    setupTaskWorkerByZone(&worker, zoneListModel()->zoneRowAt(zoneIndex));

    return worker.saveAddressesAsText(filePath);
}

void TaskInfoZoneDownloader::setupTaskWorker()
{
    m_success = true;
    m_zoneIndex = 0;
    m_zoneNames.clear();

    if (isAllZonesRun()) {
        m_failedZonesMask = 0;
    }

    clearSubResults();

    setupNextTaskWorker();
}

// A run of all Zones requested meanwhile doesn't repeat the current one
void TaskInfoZoneDownloader::addPendingZones(quint32 zonesMask)
{
    if (zonesMask == allZonesMask && isAllZonesRun())
        return;

    m_pendingZonesMask |= zonesMask;
}

// Returns false when the run is finished: the pending Zones' run is started already
bool TaskInfoZoneDownloader::setupNextTaskWorker()
{
    m_zoneIndex = nextZoneIndex(m_zoneIndex);

    if (m_zoneIndex >= zoneListModel()->rowCount()) {
        finishZones();
        return false;
    }

    abortTask();

    TaskInfo::setupTaskWorker();
    auto worker = zoneDownloader();

    m_zone = zoneListModel()->zoneRowAt(m_zoneIndex);

    setupTaskWorkerByZone(worker, m_zone);

    insertZoneId(m_zones.zonesMask, worker->zoneId());

    return true;
}

// Skips the Zones not to run
int TaskInfoZoneDownloader::nextZoneIndex(int zoneIndex) const
{
    const int rowCount = zoneListModel()->rowCount();

    while (zoneIndex < rowCount
            && !containsZoneId(m_runZonesMask, zoneListModel()->zoneRowAt(zoneIndex).zoneId)) {
        ++zoneIndex;
    }

    return zoneIndex;
}

void TaskInfoZoneDownloader::finishZones()
{
    const bool aborted = this->aborted();
    const bool allZones = isAllZonesRun();

    if (aborted || !allZones) {
        loadZones(); // the rest of the Zones from the cache
    }

    emitZonesUpdated();

    finishRunZones(allZones);

    runPendingZones(aborted);
}

// A run of some Zones doesn't delay the next run of all, unless it's the task's retry
void TaskInfoZoneDownloader::finishRunZones(bool allZones)
{
    if (allZones || m_retryRun) {
        TaskInfo::handleFinished(m_success);
    } else {
        finishRun(m_success);
    }
}

// Also the Zones requested by the run's finish
void TaskInfoZoneDownloader::runPendingZones(bool aborted)
{
    const quint32 pendingZonesMask = m_pendingZonesMask;

    m_retryRun = false;
    m_runZonesMask = allZonesMask;
    m_pendingZonesMask = 0;

    // The Zones of the DB being replaced by the Import aren't run
    if (pendingZonesMask != 0 && !aborted) {
        runZones(pendingZonesMask);
    }
}

void TaskInfoZoneDownloader::setupTaskWorkerByZone(
        TaskZoneDownloader *worker, const Zone &zone) const
{
    const ZoneSourceWrapper zoneSource(zoneListModel()->zoneSourceByCode(zone.sourceCode));
    const ZoneTypeWrapper zoneType(zoneListModel()->zoneTypeByCode(zoneSource.zoneType()));

    worker->setZoneEnabled(zone.enabled);
    worker->setSort(zoneType.sort());
    worker->setIsHosts(zoneType.isHosts());
    worker->setIsJson(zoneType.isJson());
    worker->setHostSubdomains(zoneSource.subdomains());
    worker->setEmptyNetMask(zoneType.emptyNetMask());
    worker->setZoneId(zone.zoneId);
    worker->setZoneName(zone.zoneName);
    worker->setUrl(zoneUrl(zone, zoneSource));
    worker->setFormData(zoneFormData(zone, zoneSource));
    worker->setJsonFilter(zoneJsonFilter(zone, zoneSource));
    worker->setTextInline(zone.textInline);
    worker->setPattern(zoneType.pattern());
    worker->setAddressCount(zone.addressCount);
    worker->setTextChecksum(zone.textChecksum);
    worker->setBinChecksum(zone.binChecksum);
    worker->setCachePath(cachePath());
    worker->setSourceModTime(zone.sourceModTime);
    worker->setLastSuccess(zone.lastSuccess);
}

void TaskInfoZoneDownloader::setZoneFailed(int zoneId, bool failed)
{
    m_failedZonesMask &= ~Zone::zoneBit(zoneId);

    if (failed) {
        insertZoneId(m_failedZonesMask, zoneId);
    }
}

QString TaskInfoZoneDownloader::zoneUrl(const Zone &zone) const
{
    const ZoneSourceWrapper zoneSource(zoneListModel()->zoneSourceByCode(zone.sourceCode));

    return zoneUrl(zone, zoneSource);
}

QString TaskInfoZoneDownloader::zoneUrl(const Zone &zone, const ZoneSourceWrapper &zoneSource)
{
    return zone.customUrl ? zone.url : zoneSource.url();
}

QString TaskInfoZoneDownloader::zoneFormData(const Zone &zone, const ZoneSourceWrapper &zoneSource)
{
    return zone.customUrl ? zone.formData : zoneSource.formData();
}

QString TaskInfoZoneDownloader::zoneJsonFilter(
        const Zone &zone, const ZoneSourceWrapper &zoneSource)
{
    return zone.customUrl ? zone.jsonFilter : zoneSource.jsonFilter();
}

void TaskInfoZoneDownloader::handleFinished(bool success)
{
    processSubResult(success);

    if (aborted()) {
        m_success = false;
        m_zoneIndex = INT_MAX;
    } else {
        // A failed disabled Zone doesn't fail the run
        const bool failed = !success && zoneDownloader()->zoneEnabled();

        setZoneFailed(zoneDownloader()->zoneId(), failed);

        if (failed) {
            m_success = false;
        }

        ++m_zoneIndex;
    }

    if (setupNextTaskWorker()) {
        runTaskWorker();
    }
}

void TaskInfoZoneDownloader::processSubResult(bool success)
{
    if (aborted() && !success)
        return;

    auto worker = zoneDownloader();

    Zone zone = m_zone;
    zone.addressCount = worker->addressCount();
    zone.textChecksum = worker->textChecksum();
    zone.binChecksum = worker->binChecksum();

    zone.sourceModTime = worker->sourceModTime();
    zone.lastRun = DateUtil::now();
    zone.lastSuccess = success ? zone.lastRun : worker->lastSuccess();

    confZoneManager()->updateZoneResult(zone);

    addSubResult(worker);
}

void TaskInfoZoneDownloader::clearSubResults()
{
    m_zones = {};
}

void TaskInfoZoneDownloader::addSubResult(TaskZoneDownloader *worker)
{
    if (worker->changed()) {
        m_zoneNames.append(worker->zoneName());
    }

    // A run of some Zones loads all of them from the cache at its end
    if (!isAllZonesRun())
        return;

    if (!worker->changed() && !worker->loadAddresses())
        return;

    addZoneData(m_zones, *worker);
}

void TaskInfoZoneDownloader::addZoneData(ZonesData &zones, const TaskZoneDownloader &worker)
{
    const auto &zoneData = worker.zoneData();
    const int size = zoneData.size();

    if (size == 0)
        return;

    zones.dataSize += size;
    zones.zonesData.append(zoneData);

    insertZoneId(zones.dataZonesMask, worker.zoneId());

    if (worker.zoneEnabled()) {
        insertZoneId(zones.enabledMask, worker.zoneId());
    }
}

void TaskInfoZoneDownloader::emitZonesUpdated()
{
    emit taskManager()->zonesUpdated(
            m_zones.dataZonesMask, m_zones.enabledMask, m_zones.dataSize, m_zones.zonesData);

    removeOrphanCacheFiles();

    clearSubResults();
}

void TaskInfoZoneDownloader::insertZoneId(quint32 &zonesMask, int zoneId)
{
    zonesMask |= Zone::zoneBit(zoneId);
}

bool TaskInfoZoneDownloader::containsZoneId(quint32 zonesMask, int zoneId)
{
    return (zonesMask & Zone::zoneBit(zoneId)) != 0;
}

void TaskInfoZoneDownloader::loadZones()
{
    m_zones = loadZonesData();
}

void TaskInfoZoneDownloader::removeOrphanCacheFiles()
{
    const auto fileInfos = QDir(cachePath()).entryInfoList(QDir::Files);
    for (const auto &fi : fileInfos) {
        const auto zoneId = fi.baseName().toInt();
        if (zoneId != 0 && !containsZoneId(m_zones.zonesMask, zoneId)) {
            FileUtil::removeFile(fi.filePath());
        }
    }
}

QString TaskInfoZoneDownloader::cachePath() const
{
    return settings()->cachePath() + "zones/";
}
