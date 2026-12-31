#ifndef APPINFOROW_H
#define APPINFOROW_H

#include <QWidget>

#include <functional>

QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class AppInfo;

// The current program's path, publisher (the signer or the file's version info) and product,
// updated by the AppInfoCache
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
    QLayout *setupProductLayout();

    void updateProduct(const AppInfo &appInfo);
    void updatePublisherToolTip();

private:
    std::function<QString()> m_appPathFunc;

    QString m_filePath;
    QString m_signerSubject; // of a valid signature only

    QToolButton *m_btAppCopyPath = nullptr;
    QToolButton *m_btAppOpenFolder = nullptr;
    QLineEdit *m_lineAppPath = nullptr;
    QLabel *m_iconCompany = nullptr;
    QLabel *m_labelCompanyName = nullptr;
    QLabel *m_labelNoPublisher = nullptr;
    QLabel *m_labelSignStatus = nullptr;
    QLabel *m_labelProductName = nullptr;
};

#endif // APPINFOROW_H
