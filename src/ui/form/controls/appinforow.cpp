#include "appinforow.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QToolButton>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfoutil.h>
#include <fortglobal.h>
#include <util/guiutil.h>

#include "appproductrow.h"
#include "controlutil.h"

using namespace Fort;

AppInfoRow::AppInfoRow(const std::function<QString()> &appPathFunc, QWidget *parent) :
    QWidget(parent), m_appPathFunc(appPathFunc)
{
    setupUi();

    refresh();

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &AppInfoRow::refresh);
}

void AppInfoRow::retranslateUi()
{
    m_btAppCopyPath->setToolTip(tr("Copy Path"));
    m_btAppOpenFolder->setToolTip(tr("Open Folder"));

    m_appProductRow->retranslateUi();
}

void AppInfoRow::setupUi()
{
    m_btAppCopyPath = ControlUtil::createIconToolButton(":/icons/page_copy.png");
    m_btAppCopyPath->setObjectName("btAppCopyPath");
    m_btAppOpenFolder = ControlUtil::createIconToolButton(":/icons/folder.png");
    m_btAppOpenFolder->setObjectName("btAppOpenFolder");

    m_lineAppPath = ControlUtil::createLineLabel();
    m_lineAppPath->setObjectName("lineAppPath");

    m_appProductRow = new AppProductRow();

    connect(m_btAppCopyPath, &QAbstractButton::clicked, this, &AppInfoRow::appCopyPath);
    connect(m_btAppOpenFolder, &QAbstractButton::clicked, this, &AppInfoRow::appOpenFolder);

    auto layout = ControlUtil::createHLayout();
    layout->addWidget(m_btAppCopyPath);
    layout->addWidget(m_btAppOpenFolder);
    layout->addWidget(m_lineAppPath, 1);
    layout->addWidget(m_appProductRow);

    setLayout(layout);
}

void AppInfoRow::refresh()
{
    const QString appPath = m_appPathFunc();
    const auto appInfo = appInfoCache()->appInfo(appPath, /*withSign=*/true);

    m_filePath = appInfo.filePath(appPath);

    m_lineAppPath->setText(appPath);

    m_appProductRow->setAppInfo(appInfo);
}

void AppInfoRow::appCopyPath()
{
    GuiUtil::setClipboardData(m_lineAppPath->text());
}

void AppInfoRow::appOpenFolder()
{
    AppInfoUtil::openFolder(m_filePath);
}
