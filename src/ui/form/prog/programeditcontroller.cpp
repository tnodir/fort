#include "programeditcontroller.h"

#include <conf/confappmanager.h>
#include <conf/confpublishermanager.h>
#include <form/publisher/publisherscontroller.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

namespace {

// Not known by its signer (new or deleted meanwhile) or by its roots
bool isPublisherAdded(const Publisher &publisher, const Publisher &knownPublisher)
{
    if (publisher.signer.isEmpty())
        return false;

    return !knownPublisher.isValid() || !knownPublisher.hasRoots(publisher.roots);
}

}

ProgramEditController::ProgramEditController(QObject *parent) : BaseController(parent) { }

void ProgramEditController::initialize(const App &app, const QVector<qint64> &appIdList)
{
    m_isWildcard = app.isWildcard;
    m_app = app;
    m_appIdList = appIdList;

    emit retranslateUi();

    emit initializePage(m_app);
}

bool ProgramEditController::addOrUpdateApp(App &app, bool onlyUpdate)
{
    if (confAppManager()->addOrUpdateApp(app, onlyUpdate))
        return true;

    showSaveAppError();

    return false;
}

bool ProgramEditController::updateApp(App &app)
{
    if (confAppManager()->updateApp(app))
        return true;

    showSaveAppError();

    return false;
}

bool ProgramEditController::updateAppName(qint64 appId, const QString &appName)
{
    return confAppManager()->updateAppName(appId, appName);
}

void ProgramEditController::closeWindow()
{
    emit closeDialog();
}

void ProgramEditController::switchWildcard()
{
    m_isWildcard = !m_isWildcard;

    emit isWildcardSwitched();

    emit retranslateUi();
}

void ProgramEditController::saveChanges()
{
    if (save()) {
        emit closeOnSave();
    }
}

// The Service may update the snapshot while the window is open
void ProgramEditController::updateFileSnapshot()
{
    if (isNew() || m_app.isWildcard)
        return;

    m_app.fileSnapshot = confAppManager()->appFileSnapshot(m_app.appId, m_app.appPath);
}

bool ProgramEditController::save()
{
    const bool isSingleSelection = this->isSingleSelection();

    if (isSingleSelection && !checkValidateFields()) {
        return false;
    }

    updateFileSnapshot();

    App app;
    app.appId = m_app.appId;

    emit fillApp(app);

    // Edit selected apps
    if (!isSingleSelection) {
        return saveMulti(app);
    }

    return saveSingleWithFile(app);
}

bool ProgramEditController::saveSingleWithFile(App &app)
{
    // By the file checks' option filled
    ProgramFileOptions opt;
    emit fillAppFile(app, opt);

    // The dialog's list may be stale
    const Publisher knownPublisher =
            confPublisherManager()->publisherBySigner(opt.publisher.signer);

    if (!addAppPublisher(app, opt.publisher, knownPublisher))
        return false;

    if (!saveSingle(app)) {
        revertAppPublisher(knownPublisher, opt.publisher);
        return false;
    }

    return saveFileOptions(app, opt);
}

bool ProgramEditController::saveFileOptions(const App &app, const ProgramFileOptions &opt)
{
    if (opt.trustPublisher
            && !PublishersController::trustFilePublisher(opt.filePublisher, errorTitle()))
        return false;

    // A new Program has no files' snapshots
    if (isNew())
        return true;

    if (opt.acceptFileChanges && !confAppManager()->acceptAppFileChanges(app.appId)) {
        showSaveAppError();
        return false;
    }

    return true;
}

// The publisher not known by its signer (new or deleted meanwhile) is added, the known one by
// another root takes the file's root
bool ProgramEditController::addAppPublisher(
        App &app, Publisher &publisher, const Publisher &knownPublisher)
{
    const bool isAdded = isPublisherAdded(publisher, knownPublisher);

    publisher.publisherId = knownPublisher.publisherId;

    if (isAdded && !confPublisherManager()->addPublisher(publisher)) {
        windowManager()->showErrorBox(tr("Failed to add the publisher!"));
        return false;
    }

    app.publisherId = publisher.publisherId;

    return true;
}

// The publisher added or its root appended for the Program isn't kept
void ProgramEditController::revertAppPublisher(
        const Publisher &knownPublisher, const Publisher &publisher)
{
    if (!isPublisherAdded(publisher, knownPublisher))
        return;

    if (knownPublisher.isValid()) {
        confPublisherManager()->updatePublisherRoots(knownPublisher);
    } else {
        confPublisherManager()->deletePublisher(publisher.publisherId);
    }
}

bool ProgramEditController::saveSingle(App &app)
{
    // Add new app or edit non-selected app
    if (m_appIdList.isEmpty()) {
        const bool onlyUpdate = app.isValid();

        return addOrUpdateApp(app, onlyUpdate);
    }

    // Edit selected app
    return saveApp(app);
}

bool ProgramEditController::saveApp(App &app)
{
    if (!app.isOptionsEqual(m_app)) {
        return updateApp(app);
    }

    if (!app.isNameEqual(m_app)) {
        return updateAppName(app.appId, app.appName);
    }

    return true;
}

bool ProgramEditController::saveMulti(App &app)
{
    for (qint64 appId : std::as_const(m_appIdList)) {
        const auto appRow = confAppManager()->appById(appId);

        app.appId = appId;
        app.appOriginPath = appRow.appOriginPath;
        app.appPath = appRow.appPath;
        app.appName = appRow.appName;
        app.isWildcard = appRow.isWildcard;
        app.publisherId = appRow.publisherId;
        app.fileSnapshot = appRow.fileSnapshot;

        if (!updateApp(app))
            return false;
    }

    return true;
}

void ProgramEditController::showSaveAppError() const
{
    windowManager()->showErrorBox(
            tr("Failed to save the program!\nPlease check other program with the same path."));
}

bool ProgramEditController::checkValidateFields()
{
    bool ok = false;
    emit validateFields(ok);
    return ok;
}

void ProgramEditController::warnDangerousOption() const
{
    windowManager()->showErrorBox(
            tr("Attention: This option is very dangerous!!!\n\n"
               "Be careful when killing a system services or other important programs!\n"
               "It can cause a Windows malfunction or totally unusable."));
}

void ProgramEditController::warnRestartNeededOption() const
{
    windowManager()->showErrorBox(
            tr("Attention: This option only affects new processes!\n\n"
               "Please restart the running program to take effect of this option."));
}
