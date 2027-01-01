#ifndef DNSPAGE_H
#define DNSPAGE_H

#include "optbasepage.h"

class DnsServersTest;
class HostZonesSelector;
class PlainTextEdit;

struct DnsForwarderStatus;
struct DnsServerResult;

class DnsPage : public OptBasePage
{
    Q_OBJECT

public:
    explicit DnsPage(OptionsController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "dns-tab"; }

    // The adapters' DNS servers and the providers; no current item: the custom ones
    static QComboBox *createServersComboBox(const QStringList &servers);
    static void retranslateServersComboBox(QComboBox *c);

    static QString nrptRuleIgnoredText();

    static DnsForwarderStatus forwarderStatus();

    // Of an error status
    static QString forwarderWarningText(const DnsForwarderStatus &status);

public slots:
    void onResetToDefault() override;

protected slots:
    void onRetranslateUi() override;

private:
    void retranslateServers();
    void retranslateLogQueries();

    void setupUi();
    void setupForwarderBox();
    QLayout *setupServersLayout();
    void setupComboServers();
    void setupTestButton();
    void setupEditServers();
    void setupMixedServersWarning();
    void setupTestResults();
    QLayout *setupBlockZonesLayout();
    void setupForwarderErrorWarning();

    void onBlockZonesEdited();

    void updateForwarderErrorWarning();
    void updateMixedServersWarning(const QStringList &servers);

    void testServers();
    void updateTestResults();

    static QString systemQueriesText(const DnsForwarderStatus &status);
    static QString forwarderErrorText(const DnsForwarderStatus &status);
    static QString notStartedErrorText(const DnsForwarderStatus &status);
    static QString receivingErrorText(const DnsForwarderStatus &status);
    static QString noAdaptersServersText();
    static QString blockZonesErrorText(const QString &errorMessage);
    static QString queriesNotSentText(const QString &cause);
    static QString queriesNotReceivedCause();
    static QString serverResultText(const DnsServerResult &result);
    static QString serverStatusText(const DnsServerResult &result);
    static QString serverAnsweredText(const DnsServerResult &result);
    static QString adaptersServersText();
    static QString mixedServersText();

private:
    QLabel *m_labelNoService = nullptr;

    QGroupBox *m_gbForwarder = nullptr;

    QCheckBox *m_cbDnsFilterEnabled = nullptr;
    QLabel *m_labelServers = nullptr;
    QComboBox *m_comboServers = nullptr;
    QPushButton *m_btTest = nullptr;
    PlainTextEdit *m_editServers = nullptr;
    QLabel *m_labelMixedServers = nullptr;
    QWidget *m_mixedServersWarning = nullptr;
    PlainTextEdit *m_editTestResults = nullptr;
    QCheckBox *m_cbRedirectByNrpt = nullptr;
    QCheckBox *m_cbAllowUnqualifiedQuery = nullptr;
    QCheckBox *m_cbBlockPorts = nullptr;
    QCheckBox *m_cbLogQueries = nullptr;
    QLabel *m_labelBlockZones = nullptr;
    HostZonesSelector *m_btBlockZones = nullptr;

    QLabel *m_labelForwarderError = nullptr;
    QWidget *m_forwarderErrorWarning = nullptr;

    DnsServersTest *m_serversTest = nullptr;
};

#endif // DNSPAGE_H
