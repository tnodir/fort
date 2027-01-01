#include "controlobjectutil.h"

#include <iterator>

#include <conf/app.h>
#include <conf/confgroupmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confscenariomanager.h>
#include <conf/confspeedlimitmanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/confzonemanager.h>
#include <conf/scenario.h>
#include <fortglobal.h>
#include <util/apptranslator.h>
#include <util/conf/confutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

struct ObjectInfo
{
    const char *title;
    int (*maxId)();
    QString (*nameById)(int id); // empty when not found
};

QString scenarioNameById(int id)
{
    Scenario scenario;

    return confScenarioManager()->loadScenarioById(scenario, id)
            ? ControlObjectUtil::scenarioName(scenario)
            : QString();
}

// Sync with enum ControlObjectUtil::ObjectType
inline constexpr ObjectInfo objectInfos[] = {
    { .title = "Group",
            .maxId = &ConfUtil::groupMaxCount,
            .nameById = [](int id) { return confGroupManager()->groupNameById(id); } },
    { .title = "Zone",
            .maxId = &ConfUtil::zoneMaxCount,
            .nameById = [](int id) { return confZoneManager()->zoneNameById(id); } },
    { .title = "Speed Limit",
            .maxId = &ConfUtil::speedLimitMaxCount,
            .nameById = [](int id) { return confSpeedLimitManager()->speedLimitNameById(id); } },
    { .title = "Proxy",
            .maxId = &ConfUtil::proxyMaxCount,
            .nameById = [](int id) { return confProxyManager()->proxyNameById(id); } },
    { .title = "Time Period",
            .maxId = &ConfUtil::timePeriodMaxCount,
            .nameById = [](int id) { return confTimePeriodManager()->timePeriodNameById(id); } },
    { .title = "Scenario",
            .maxId = [] { return Scenario::MaxCount; },
            .nameById = &scenarioNameById },
};

static_assert(std::size(objectInfos) == ControlObjectUtil::ObjectTypeCount);

struct ObjectField
{
    bool isList;
    ControlObjectUtil::ObjectType type;
    const char *key;
};

inline constexpr ObjectField objectFields[] = {
    { .isList = true, .type = ControlObjectUtil::ObjectGroup, .key = "groups" },
    { .isList = true, .type = ControlObjectUtil::ObjectZone, .key = "acceptZones" },
    { .isList = true, .type = ControlObjectUtil::ObjectZone, .key = "rejectZones" },
    { .isList = false, .type = ControlObjectUtil::ObjectSpeedLimit, .key = "inLimit" },
    { .isList = false, .type = ControlObjectUtil::ObjectSpeedLimit, .key = "outLimit" },
    { .isList = false, .type = ControlObjectUtil::ObjectProxy, .key = "proxy" },
    { .isList = false, .type = ControlObjectUtil::ObjectPeriod, .key = "period" },
};

bool isNumber(const QString &text)
{
    bool ok;
    text.toInt(&ok);

    return ok;
}

QStringList idsByName(const ObjectInfo &info, const QString &name)
{
    QStringList ids;

    for (int id = 1; id <= info.maxId(); ++id) {
        if (info.nameById(id) == name) {
            ids.append(QString::number(id));
        }
    }

    return ids;
}

QString namesHint(const ObjectInfo &info)
{
    QStringList names;

    for (int id = 1; id <= info.maxId(); ++id) {
        const QString name = info.nameById(id);

        if (!name.isEmpty()) {
            names.append(QString::number(id) + ' ' + name);
        }
    }

    return names.isEmpty() ? QString("None exists") : "Existing: " + names.join(", ");
}

quint8 setNotFoundError(const ObjectInfo &info, const QString &text, ProcessCommandResult &r)
{
    ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound,
            QString("%1 not found: %2").arg(info.title, text), namesHint(info));

    return 0;
}

bool objectExists(const ObjectInfo &info, int id)
{
    if (id < 1 || id > info.maxId())
        return false;

    return !info.nameById(id).isEmpty();
}

quint8 checkId(const ObjectInfo &info, const QString &text, ProcessCommandResult &r)
{
    const int id = text.toInt();

    return objectExists(info, id) ? quint8(id) : setNotFoundError(info, text, r);
}

quint8 findIdByName(const ObjectInfo &info, const QString &name, ProcessCommandResult &r)
{
    const QStringList ids = name.isEmpty() ? QStringList() : idsByName(info, name);

    if (ids.isEmpty()) {
        return setNotFoundError(info, name, r);
    }

    if (ids.size() > 1) {
        ControlCommandUtil::setErrorResult(r, Control::ErrorAmbiguous,
                QString("%1 name is ambiguous: %2").arg(info.title, name),
                "Use the id: " + ids.join(", "));
        return 0;
    }

    return quint8(ids.first().toInt());
}

// The field's number of no object: 0, and the Program's special ones of the Proxy,
// which are checked by the field's command
bool isNoObjectId(ControlObjectUtil::ObjectType type, const QString &text)
{
    bool ok;
    const int id = text.toInt(&ok);
    if (!ok)
        return false;

    switch (id) {
    case 0:
        return true;
    case App::ProxyIdNone:
    case App::ProxyIdDefault:
        return type == ControlObjectUtil::ObjectProxy;
    default:
        return false;
    }
}

bool convertToId(ControlObjectUtil::ObjectType type, QString &text, ProcessCommandResult &r)
{
    // An invalid value
    if (text.isEmpty())
        return true;

    const quint8 id = ControlObjectUtil::findId(type, text, r);

    text = QString::number(id);

    return id != 0;
}
}

quint8 ControlObjectUtil::findId(ObjectType type, const QString &text, ProcessCommandResult &r)
{
    const ObjectInfo &info = objectInfos[type];

    return isNumber(text) ? checkId(info, text, r) : findIdByName(info, text, r);
}

bool ControlObjectUtil::loadObject(ObjectType type, const QString &text,
        const std::function<bool(int id)> &loadById, ProcessCommandResult &r)
{
    const quint8 id = findId(type, text, r);
    if (id == 0)
        return false;

    if (!loadById(id)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, QString("Cannot read the ") + objectInfos[type].title);
    }

    return true;
}

bool ControlObjectUtil::convertListToIds(ObjectType type, QString &text, ProcessCommandResult &r)
{
    QStringList list = text.split(',', Qt::SkipEmptyParts);

    for (QString &item : list) {
        item = item.trimmed();

        if (!convertToId(type, item, r))
            return false;
    }

    text = list.join(',');

    return true;
}

bool ControlObjectUtil::convertFieldToIds(
        const QString &key, QString &text, ProcessCommandResult &r)
{
    for (const auto &field : objectFields) {
        if (key != QLatin1String(field.key))
            continue;

        if (field.isList) {
            return convertListToIds(field.type, text, r);
        }

        return isNoObjectId(field.type, text) || convertToId(field.type, text, r);
    }

    return true;
}

QString ControlObjectUtil::scenarioName(const Scenario &scenario)
{
    const AppTranslator::SourceTextScope sourceTextScope;

    return scenario.displayName();
}
