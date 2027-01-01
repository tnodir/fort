#include "setupfilecheckspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

#include <conf/confpublishermanager.h>
#include <conf/inioptions.h>
#include <conf/publisher.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <form/opt/pages/optionspage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

namespace {

bool isPublisherTrusted(const Publisher &known)
{
    const Publisher publisher = confPublisherManager()->publisherBySigner(known.signer);

    return publisher.isValid() && confPublisherManager()->isPublisherTrusted(publisher.publisherId);
}

// Partially checked, when only some of the publishers are trusted
Qt::CheckState publishersTrustState(Publisher::KnownGroup group)
{
    const QVector<Publisher> knownPublishers = Publisher::knownPublishers(group);

    int trustedCount = 0;

    for (const Publisher &known : knownPublishers) {
        trustedCount += isPublisherTrusted(known);
    }

    if (trustedCount == 0)
        return Qt::Unchecked;

    return (trustedCount == knownPublishers.size()) ? Qt::Checked : Qt::PartiallyChecked;
}

bool savePublisherTrusted(const Publisher &known, bool trusted)
{
    if (trusted == isPublisherTrusted(known))
        return true;

    Publisher publisher = confPublisherManager()->publisherBySigner(known.signer);

    // Missing after a backup's import till the next start
    if (!publisher.isValid()) {
        publisher = known;
        return confPublisherManager()->addTrustedPublisher(publisher);
    }

    return confPublisherManager()->updateTrustedPublisherEnabled(publisher.publisherId, trusted);
}

void savePublishersTrustState(Publisher::KnownGroup group, Qt::CheckState state)
{
    if (state == Qt::PartiallyChecked)
        return;

    QStringList failedNames;

    for (const Publisher &known : Publisher::knownPublishers(group)) {
        if (!savePublisherTrusted(known, state == Qt::Checked)) {
            failedNames.append(known.name);
        }
    }

    if (!failedNames.isEmpty()) {
        windowManager()->showErrorBox(
                SetupFileChecksPage::tr("Cannot change the trust of the publishers: %1")
                        .arg(failedNames.join(", ")));
    }
}

}

SetupFileChecksPage::SetupFileChecksPage(OptionsController *ctrl, QWidget *parent) :
    SetupBasePage(ctrl, parent)
{
    setupUi();
    setupController();
}

QString SetupFileChecksPage::title() const
{
    return tr("File Checks");
}

QString SetupFileChecksPage::summaryText() const
{
    return tr("Fort Firewall can check the programs' files: who has signed them, whether they are "
              "replaced and how many antivirus engines detect them.");
}

QString SetupFileChecksPage::descriptionText() const
{
    return tr("The trusted publishers are in the Publishers window, the rest is in the Options.");
}

void SetupFileChecksPage::onAboutToSave()
{
    iniValueSetter(&IniOptions::fileChangeAskMode, &IniOptions::setFileChangeAskMode)(
            m_comboFileChangeAsk->currentIndex());
    iniValueSetter(&IniOptions::virusTotalMode, &IniOptions::setVirusTotalMode)(
            m_comboVirusTotalMode->currentIndex());

    saveVirusTotalApiKey();
}

void SetupFileChecksPage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    m_cbTrustWindows->setText(tr("Trust the files of Windows"));
    m_cbTrustMicrosoft->setText(tr("Trust the other programs of Microsoft"));

    OptionsPage::retranslateFileChangeAsk(m_labelFileChangeAsk, m_comboFileChangeAsk);

    m_labelVirusTotal->setText("VirusTotal");

    OptionsPage::retranslateVirusTotalMode(m_labelVirusTotalMode, m_comboVirusTotalMode);
    OptionsPage::retranslateVirusTotalApiKey(m_labelVirusTotalApiKey, m_editVirusTotalApiKey);
}

void SetupFileChecksPage::setupController()
{
    connect(ctrl(), &OptionsController::saved, this, &SetupFileChecksPage::onSaved);
}

void SetupFileChecksPage::setupUi()
{
    // Trusted Publishers
    setupTrustedPublishers();

    // File Change Ask Mode
    setupFileChangeAsk();

    // VirusTotal
    m_labelVirusTotal = ControlUtil::createLabel();

    setupVirusTotalMode();
    setupVirusTotalApiKey();

    // Sync with hintTexts()
    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    addWidgetWithHint(layout, m_cbTrustWindows);
    addWidgetWithHint(layout, m_cbTrustMicrosoft);
    addRowWithHint(layout, m_labelFileChangeAsk, m_comboFileChangeAsk);
    layout->addWidget(ControlUtil::createHSeparator());
    addWidgetWithHint(layout, m_labelVirusTotal);
    addRowWithHint(layout, m_labelVirusTotalMode, m_comboVirusTotalMode);
    addRowWithHint(layout, m_labelVirusTotalApiKey, m_editVirusTotalApiKey);

    setupPageLayout(layout);
}

void SetupFileChecksPage::setupTrustedPublishers()
{
    m_cbTrustWindows = ControlUtil::createCheckBox();
    m_cbTrustWindows->setObjectName("cbTrustWindows");
    m_cbTrustWindows->setCheckState(publishersTrustState(Publisher::KnownWindows));

    m_cbTrustMicrosoft = ControlUtil::createCheckBox();
    m_cbTrustMicrosoft->setObjectName("cbTrustMicrosoft");
    m_cbTrustMicrosoft->setCheckState(publishersTrustState(Publisher::KnownMicrosoft));
}

void SetupFileChecksPage::setupFileChangeAsk()
{
    m_labelFileChangeAsk = ControlUtil::createLabel();

    m_comboFileChangeAsk = ControlUtil::createComboBox();
    m_comboFileChangeAsk->setObjectName("comboFileChangeAsk");

    // Selects the saved mode
    OptionsPage::retranslateFileChangeAsk(
            m_labelFileChangeAsk, m_comboFileChangeAsk, ini().fileChangeAskMode());
}

void SetupFileChecksPage::setupVirusTotalMode()
{
    m_labelVirusTotalMode = ControlUtil::createLabel();

    m_comboVirusTotalMode = ControlUtil::createComboBox();
    m_comboVirusTotalMode->setObjectName("comboVirusTotalMode");

    // Selects the saved mode
    OptionsPage::retranslateVirusTotalMode(
            m_labelVirusTotalMode, m_comboVirusTotalMode, ini().virusTotalMode());
}

void SetupFileChecksPage::setupVirusTotalApiKey()
{
    m_labelVirusTotalApiKey = ControlUtil::createLabel();

    m_editVirusTotalApiKey = OptionsPage::createVirusTotalApiKeyEdit(ini().virusTotalApiKey());
}

void SetupFileChecksPage::saveVirusTotalApiKey()
{
    const QString apiKey = m_editVirusTotalApiKey->text().trimmed();

    if (apiKey == ini().virusTotalApiKey())
        return;

    if (OptionsPage::saveVirusTotalApiKey(ini(), apiKey)) {
        ctrl()->setIniEdited();
    }
}

void SetupFileChecksPage::onSaved()
{
    savePublishersTrustState(Publisher::KnownWindows, m_cbTrustWindows->checkState());
    savePublishersTrustState(Publisher::KnownMicrosoft, m_cbTrustMicrosoft->checkState());
}

QStringList SetupFileChecksPage::hintTexts() const
{
    // Sync with setupUi()
    return {
        tr("The programs and services signed by \"Microsoft Windows\" are allowed in any Filter "
           "Mode, the updates and telemetry of Windows too. Otherwise the new ones are asked about "
           "or blocked as any other program.\n"
           "The tools, which can run others' code or download files, e.g. PowerShell and curl, "
           "aren't covered. The programs already in the Programs list keep their action."),
        tr("The programs signed by \"Microsoft Corporation\", e.g. Edge, Office and Visual Studio, "
           "are allowed likewise. Some of them can run others' code too, e.g. the macros of Office "
           "and the extensions of Visual Studio Code."),
        tr("When an allowed program's file is replaced, ask about the program again. An update "
           "signed by the same publisher isn't asked about."),
        tr("Shows how many antivirus engines detect a program's file. Only the file's SHA-256 is "
           "sent, not the file.\n"
           "It doesn't depend on the publishers: the result is only shown, it neither allows nor "
           "blocks the program."),
        tr("The programs allowed by a trusted publisher don't show the alert window, so they "
           "aren't checked automatically."),
        tr("Nothing is checked without the key: get it in your VirusTotal account.") + '\n'
                + OptionsPage::virusTotalLimitsText() + '.',
    };
}
