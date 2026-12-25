#ifndef NETWORKPATHFIELD_H
#define NETWORKPATHFIELD_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QLabel)

// The warning about a path of the user's network drive: the driver sees its files by the UNC path
class NetworkPathField : public QWidget
{
    Q_OBJECT

public:
    explicit NetworkPathField(QWidget *parent = nullptr);

    // Shown for the text's first line of a network drive
    void setPathText(const QString &text);

public slots:
    void retranslateUi();

private:
    void setupUi();

private:
    QLabel *m_labelWarning = nullptr;

    QString m_drive;
    QString m_networkName;
};

#endif // NETWORKPATHFIELD_H
