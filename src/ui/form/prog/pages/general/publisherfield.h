#ifndef PUBLISHERFIELD_H
#define PUBLISHERFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QComboBox)

// The Program's required publisher: for an exact path the file's or the current one,
// for a mask any known one
class PublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherField(QWidget *parent = nullptr);

    QComboBox *comboPublisher() const { return m_comboPublisher; }

    // The selected one: the file's publisher not known yet has no id,
    // known by another root it has the file's root to append
    Publisher publisher() const;

    // The file's valid signature's one: without an id, with the file's root
    const Publisher &filePublisher() const { return m_filePublisher; }

    void initialize(quint16 publisherId, bool isWildcard);

    // The file's signature: its publisher is offered for an exact path
    void setAppInfo(const AppInfo &appInfo, bool isWildcard);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void fillComboPublisher(const Publisher &selectPublisher);

    QVector<Publisher> exactPathPublishers() const;
    Publisher knownFilePublisher() const;

    QString publisherText(const Publisher &publisher) const;

private:
    bool m_isWildcard = false;

    QComboBox *m_comboPublisher = nullptr;

    Publisher m_currentPublisher;
    Publisher m_filePublisher;
    QVector<Publisher> m_knownPublishers;
    QVector<Publisher> m_publishers; // the combo's items after "None"
};

#endif // PUBLISHERFIELD_H
