#ifndef PUBLISHERFIELD_H
#define PUBLISHERFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QLabel)

class PublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherField(QWidget *parent = nullptr);

    QComboBox *comboPublisher() const { return m_comboPublisher; }

    bool hasPublisher() const;

    // The selected one: the file's publisher not known yet has no id
    Publisher publisher() const;

    // The file's valid signature's one: it has no id, if not known yet
    Publisher filePublisher() const;

    void initialize(quint16 publisherId);

    // The file's signature: its publisher is offered, if not known yet
    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void retranslateSignStatus();

    void fillComboPublisher(const QString &selectSigner);
    QString currentSigner() const;

private:
    AppInfo::SignStatus m_signStatus = AppInfo::SignNone;

    QComboBox *m_comboPublisher = nullptr;
    QLabel *m_labelSignStatus = nullptr;

    Publisher m_filePublisher;
    QVector<Publisher> m_knownPublishers;
    QVector<Publisher> m_publishers; // the combo's items after "None"
};

#endif // PUBLISHERFIELD_H
