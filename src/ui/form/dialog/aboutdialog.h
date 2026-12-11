#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

#include <QCoreApplication>

class AboutDialog
{
    Q_DECLARE_TR_FUNCTIONS(AboutDialog)

public:
    static void show();

private:
    static QString text();
};

#endif // ABOUTDIALOG_H
