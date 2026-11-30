#ifndef DIALOGSIZEKEEPER_H
#define DIALOGSIZEKEEPER_H

#include <QObject>

// Saves a dialog's size on its hiding and expands its default size to the saved one on its showing,
// only by the orientations given
class DialogSizeKeeper : public QObject
{
    Q_OBJECT

public:
    explicit DialogSizeKeeper(QWidget *dialog, const QString &iniGroup,
            Qt::Orientations orientations = Qt::Horizontal | Qt::Vertical);

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *dialog() const;

    void expandToSaved();
    void saveSize();

private:
    Qt::Orientations m_orientations;

    QString m_iniGroup;
};

#endif // DIALOGSIZEKEEPER_H
