#ifndef APPINFOROW_H
#define APPINFOROW_H

#include <QWidget>

#include <functional>

QT_FORWARD_DECLARE_CLASS(QLineEdit)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class AppProductRow;

// The current program's path, version and signature, updated by the AppInfoCache
class AppInfoRow : public QWidget
{
    Q_OBJECT

public:
    explicit AppInfoRow(const std::function<QString()> &appPathFunc, QWidget *parent = nullptr);

    void retranslateUi();

public slots:
    void refresh();

    void appCopyPath();
    void appOpenFolder();

private:
    void setupUi();

private:
    std::function<QString()> m_appPathFunc;

    QString m_filePath;

    QToolButton *m_btAppCopyPath = nullptr;
    QToolButton *m_btAppOpenFolder = nullptr;
    QLineEdit *m_lineAppPath = nullptr;
    AppProductRow *m_appProductRow = nullptr;
};

#endif // APPINFOROW_H
