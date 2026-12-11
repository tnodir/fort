#include "aboutdialog.h"

#include <QApplication>

#include <form/dialog/dialogutil.h>
#include <fort_version.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/stringutil.h>

namespace {

struct Attribution
{
    const char *authorUrl;
    const char *author;
    const char *licenseUrl;
    const char *license;
};

inline constexpr Attribution dbIpAttribution = {
    .authorUrl = "https://db-ip.com",
    .author = "DB-IP",
    .licenseUrl = "https://creativecommons.org/licenses/by/4.0/",
    .license = "CC BY 4.0",
};

inline constexpr Attribution fatCowAttribution = {
    .authorUrl = "http://www.fatcow.com/free-icons",
    .author = "FatCow",
    .licenseUrl = "https://creativecommons.org/licenses/by/3.0/us/",
    .license = "CC BY 3.0 US",
};

QString attributionText(const QString &format, const Attribution &a)
{
    return format.arg(StringUtil::linkText(a.authorUrl, a.author),
            StringUtil::linkText(a.licenseUrl, a.license));
}

}

void AboutDialog::show()
{
    auto box = DialogUtil::createMessageBox({
            .icon = QMessageBox::NoIcon,
            .buttons = QMessageBox::Ok,
            .text = text(),
            .title = tr("About"),
    });

    box->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/information.png"));
    box->setIconPixmap(IconCache::pixmap(":/icons/fort-96.png"));
    box->setTextFormat(Qt::RichText);

    DialogUtil::showDialog(box);
}

QString AboutDialog::text()
{
    const QString appName = QApplication::applicationDisplayName();
    const QString dbIpText = attributionText(
            tr("IP to Country Lite database by %1, licensed under %2."), dbIpAttribution);
    const QString iconsText =
            attributionText(tr("Icons by %1, licensed under %2."), fatCowAttribution);

    return QString("<b>%1</b><br>%2<br><br>%3<br><br>%4<br>%5")
            .arg(appName, APP_LEGALCOPYRIGHT, StringUtil::linkText(APP_URL, APP_URL), dbIpText,
                    iconsText);
}
