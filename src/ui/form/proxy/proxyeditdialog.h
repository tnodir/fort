#ifndef PROXYEDITDIALOG_H
#define PROXYEDITDIALOG_H

#include <QDialog>

#include <conf/proxy.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QSpinBox)

class LineEdit;
class PlainTextEdit;
class ProxiesController;
class ProxyCheck;
class ZonesSelector;

class ProxyEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ProxyEditDialog(ProxiesController *ctrl, QWidget *parent = nullptr);

    ProxiesController *ctrl() const { return m_ctrl; }

    bool isEmpty() const { return m_proxy.proxyId == 0; }

    void initialize(const Proxy &proxy);

protected slots:
    void retranslateUi();

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void initializeFocus();

    void setupController();
    void setupProxyCheck();

    void setupUi();
    QLayout *setupMainLayout();
    QLayout *setupNameLayout();
    QLayout *setupServerLayout();
    QLayout *setupOptionsLayout();
    QLayout *setupButtons();

    void updateProxyUdpEnabled();

    // Focuses the invalid field
    bool checkField(Proxy::Field field);

    // By the fields, not saved yet
    void checkProxy();
    void onProxyCheckFinished(bool ok);
    QString proxyWorkingText() const;
    void setCheckText(const QString &text, const QString &toolTip = {});

    bool save();
    bool saveProxy(Proxy &proxy);

    bool hasProxyFailure() const;

    void fillProxy(Proxy &proxy) const;

private:
    ProxiesController *m_ctrl = nullptr;

    QLabel *m_labelName = nullptr;
    LineEdit *m_editName = nullptr;
    QLabel *m_labelNotes = nullptr;
    PlainTextEdit *m_editNotes = nullptr;
    QLabel *m_labelType = nullptr;
    QComboBox *m_comboType = nullptr;
    QLabel *m_labelHost = nullptr;
    QLineEdit *m_editHost = nullptr;
    QLabel *m_labelPort = nullptr;
    QSpinBox *m_spinPort = nullptr;
    QLabel *m_labelUserName = nullptr;
    QLineEdit *m_editUserName = nullptr;
    QLabel *m_labelPassword = nullptr;
    QLineEdit *m_editPassword = nullptr;
    QCheckBox *m_cbProxyLocals = nullptr;
    QCheckBox *m_cbFilterLocalhost = nullptr;
    QCheckBox *m_cbProxyIPv6 = nullptr;
    ZonesSelector *m_btZones = nullptr;
    QCheckBox *m_cbProxyUdp = nullptr;
    QCheckBox *m_cbProxyDns = nullptr;
    QPushButton *m_btCheck = nullptr;
    QLabel *m_labelCheck = nullptr;
    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    ProxyCheck *m_proxyCheck = nullptr;

    Proxy m_proxy;
};

#endif // PROXYEDITDIALOG_H
