#ifndef SUSPICIOUSFILEFIELD_H
#define SUSPICIOUSFILEFIELD_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QLineEdit)

class AppPathChecker;

// Warns about the alerted file by its place and attributes, shown with a reason only
class SuspiciousFileField : public QWidget
{
    Q_OBJECT

public:
    explicit SuspiciousFileField(QWidget *parent = nullptr);

    void setChildProcess(bool v) { m_isChildProcess = v; }

    // The path is known before its file's check, the attribute after it
    void setFile(const AppPathChecker &pathChecker);

public slots:
    void retranslateUi();

private:
    void setupUi();

    QString warningText() const;

private:
    bool m_isChildProcess = false;
    bool m_isFileHidden = false;

    QLineEdit *m_lineReasons = nullptr;

    QString m_filePath;
};

#endif // SUSPICIOUSFILEFIELD_H
