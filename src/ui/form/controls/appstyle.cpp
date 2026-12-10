#include "appstyle.h"

#include "controlutil.h"

QIcon AppStyle::standardIcon(
        StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget) const
{
    if (standardIcon == SP_LineEditClearButton) {
        return ControlUtil::clearIcon();
    }

    return QProxyStyle::standardIcon(standardIcon, option, widget);
}
