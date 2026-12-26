#ifndef APPPRODUCTROW_H
#define APPPRODUCTROW_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QLabel)

class AppInfo;

// The program's company and product of its file's version resource
class AppProductRow : public QWidget
{
    Q_OBJECT

public:
    explicit AppProductRow(QWidget *parent = nullptr);

    // The product's name is clipped by the lack of width, not the company's one
    void setProductNameClipped();

    void setAppInfo(const AppInfo &appInfo);

    void retranslateUi();

private:
    void setupUi();

private:
    QLabel *m_iconCompany = nullptr;
    QLabel *m_labelCompanyName = nullptr;
    QLabel *m_labelNoPublisher = nullptr;
    QLabel *m_labelProductName = nullptr;
};

#endif // APPPRODUCTROW_H
