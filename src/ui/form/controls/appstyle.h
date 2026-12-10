#ifndef APPSTYLE_H
#define APPSTYLE_H

#include <QProxyStyle>

class AppStyle : public QProxyStyle
{
    Q_OBJECT

public:
    using QProxyStyle::QProxyStyle;

    QIcon standardIcon(StandardPixmap standardIcon, const QStyleOption *option = nullptr,
            const QWidget *widget = nullptr) const override;
};

#endif // APPSTYLE_H
