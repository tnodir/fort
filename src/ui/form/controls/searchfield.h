#ifndef SEARCHFIELD_H
#define SEARCHFIELD_H

#include <QLineEdit>

QT_FORWARD_DECLARE_CLASS(QMenu)

class SearchField : public QLineEdit
{
    Q_OBJECT

public:
    explicit SearchField(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    void setupUi();
    void retranslateUi();

    void addRegexpActions(QMenu *menu);
    void insertRegexpFragment(const QString &fragment);
};

#endif // SEARCHFIELD_H
