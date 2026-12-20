#ifndef PUBLISHERSELECTOR_H
#define PUBLISHERSELECTOR_H

#include <QWidget>

#include <conf/publisher.h>

class LineEdit;

// The required publisher of a mask's files
class PublisherSelector : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherSelector(QWidget *parent = nullptr);

    const Publisher &publisher() const { return m_publisher; }
    void setPublisher(const Publisher &publisher);

    void retranslateUi();

signals:
    void publisherChanged();

private:
    void refreshPublisher();
    void updatePublisherName();

    void setupUi();
    void setupController();

private:
    LineEdit *m_editPublisherName = nullptr;

    Publisher m_publisher;
};

#endif // PUBLISHERSELECTOR_H
