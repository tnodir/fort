#include "appstyle.h"

#include <util/iconutil.h>

QIcon AppStyle::standardIcon(
        StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget) const
{
    if (standardIcon == SP_LineEditClearButton) {
        return IconUtil::clearIcon();
    }

    return QProxyStyle::standardIcon(standardIcon, option, widget);
}
