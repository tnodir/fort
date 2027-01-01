#ifndef CONTROLOBJECTUTIL_H
#define CONTROLOBJECTUTIL_H

#include <QString>

#include <functional>

#include <control/control_types.h>

class Scenario;

// The objects given in the command line by their ids or unique names.
// A number is always the id.
class ControlObjectUtil
{
public:
    enum ObjectType : qint8 {
        ObjectGroup = 0,
        ObjectZone,
        ObjectSpeedLimit,
        ObjectProxy,
        ObjectPeriod,
        ObjectScenario,
        ObjectTypeCount
    };

    // The existing object's id, else 0 and the error
    static quint8 findId(ObjectType type, const QString &text, ProcessCommandResult &r);

    // Load the object of the id or unique name by the function
    static bool loadObject(ObjectType type, const QString &text,
            const std::function<bool(int id)> &loadById, ProcessCommandResult &r);

    // Replace the names of the list, separated by commas, with the ids;
    // the ids have to be of the existing objects
    static bool convertListToIds(ObjectType type, QString &text, ProcessCommandResult &r);

    // Replace the names of the field's value with the ids, if it's of objects;
    // an id has to be of an existing object, or 0 when it's not a list
    static bool convertFieldToIds(const QString &key, QString &text, ProcessCommandResult &r);

    // The default Scenario may have no own name
    static QString scenarioName(const Scenario &scenario);
};

#endif // CONTROLOBJECTUTIL_H
