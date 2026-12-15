#ifndef DIALOGUTIL_H
#define DIALOGUTIL_H

#include <QColor>
#include <QFont>
#include <QMessageBox>
#include <QObject>

struct MessageBoxArg
{
    QMessageBox::Icon icon;
    QMessageBox::StandardButtons buttons;
    const QString text;
    const QString title;
    const QString info;
};

class DialogUtil
{
public:
    static QString getOpenFileName(const QString &title, const QString &dir, const QString &filter);
    static QStringList getOpenFileNames(
            const QString &title, const QString &dir, const QString &filter);
    static QString getSaveFileName(const QString &title, const QString &dir, const QString &filter);
    static QString getExistingDir(const QString &title, const QString &dir);

    static QColor getColor(const QColor &initial = Qt::white, const QString &title = QString());

    static bool getFont(QFont &font, const QString &title = QString());

    static void setupModalDialog(QWidget *box);

    static QMessageBox *createMessageBox(const MessageBoxArg &ba, QWidget *parent = nullptr);

    static void showDialog(QWidget *box);

    // The edit dialog with its own controller, deleted on close
    template<class Dialog, class Controller>
    static Dialog *createEditDialog(QWidget *parent)
    {
        auto ctrl = new Controller();

        auto w = new Dialog(ctrl, parent);
        w->setAttribute(Qt::WA_DeleteOnClose);

        ctrl->setParent(w);

        return w;
    }
};

#endif // DIALOGUTIL_H
