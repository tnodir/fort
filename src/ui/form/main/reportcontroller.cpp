#include "reportcontroller.h"

#include <QDateTime>

#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <report/reportmanager.h>
#include <util/fileutil.h>

using namespace Fort;

namespace {

QString defaultReportFilePath()
{
    return FileUtil::pathSlash(FileUtil::documentsLocation()) + "FortReport-"
            + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".zip";
}

}

ReportController::ReportController(QObject *parent) : BaseController(parent) { }

void ReportController::createReport()
{
    if (reportManager()->isSaving())
        return;

    const auto filePath = DialogUtil::getSaveFileName(
            tr("Create Report Archive"), defaultReportFilePath(), tr("ZIP archives (*.zip)"));
    if (filePath.isEmpty())
        return;

    reportManager()->saveReport(filePath);
}
