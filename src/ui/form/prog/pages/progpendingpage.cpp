#include "progpendingpage.h"

#include <QApplication>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QToolButton>

#include <appinfo/appinfocache.h>
#include <appinfo/apppathchecker.h>
#include <conf/firewallconf.h>
#include <form/conn/allowprocessbutton.h>
#include <form/controls/allowtimebutton.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/graph/graphanimation.h>
#include <form/prog/programeditcontroller.h>
#include <form/rule/ruleswindow.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <model/apppendingconnsearchmodel.h>
#include <model/rulelistmodel.h>
#include <user/iniuser.h>
#include <util/conf/filterlinetext.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/stringutil.h>

#include "general/filesignaturefield.h"
#include "general/suspiciousfilefield.h"
#include "general/virustotalfield.h"
#include "progheaderbuttons.h"

using namespace Fort;

namespace {

inline constexpr QSize appIconSize(32, 32);
inline constexpr QSize connIconSize(16, 16);

// The long translations of a group's buttons fit in the window's width
inline constexpr int buttonsMargin = 6;
inline constexpr int buttonsSpacing = 4;
inline constexpr int buttonMinWidth = 110;

// The PID by a line label's text: added to its indent
inline constexpr int lineSpacing = 2;

// The icons by a text
inline constexpr int textSpacing = 4;
inline constexpr int countrySpacing = 4; // added to the text's one
inline constexpr int addressButtonsMargin = 6; // added to the text's one

QString textWithNote(const QString &text, const QString &note)
{
    return QString("%1 (%2)").arg(text, note);
}

// The logged path is in lower case, the program's one is as on the disk
QString appPathText(const App &app, const QString &appPath)
{
    return (app.appPath == appPath) ? StringUtil::firstLine(app.appOriginPath) : appPath;
}

// The version info's company may be anyone's: told apart from the signature's publisher
QString appToolTip(const QString &appPathText, const AppInfo &appInfo)
{
    QStringList lines = { appPathText };

    const QString productText = appInfo.productText();
    if (!productText.isEmpty()) {
        lines.append(productText);
    }

    if (!appInfo.companyName.isEmpty()) {
        lines.append(AppInfoRow::tr("Publisher by the file's version info") + ": "
                + appInfo.companyName);
    }

    return lines.join('\n');
}

// The signature's row is of the parent, which decides the child process's connection
QString childToolTip(const QString &appPathText, const AppInfo &appInfo)
{
    const QString toolTip = appToolTip(appPathText, appInfo);
    const QString signText = FileSignatureField::signatureToolTip(appInfo);

    return signText.isEmpty() ? toolTip : toolTip + '\n' + signText;
}

QString hostText(const PendingConnCard &card)
{
    const auto conn = card.connRow();
    const QStringList hostNames = card.hostNames();

    return hostNames.isEmpty() ? hostInfoCache()->hostName(conn.remoteIp, conn.isIPv6)
                               : hostNames.join(", ");
}

QString addressText(const PendingConnCard &card)
{
    const auto conn = card.connRow();

    const QString ipText = NetFormatUtil::ipToAddressText(conn.remoteIp, conn.isIPv6);
    const QString hostText = ::hostText(card);

    return hostText.isEmpty() ? ipText : textWithNote(hostText, ipText);
}

// As the Activity's flow, but the inbound one's port is local
QString connText(const PendingConnCard &card)
{
    const auto conn = card.connRow();
    const QString hostText = ::hostText(card);

    QString address = hostText.isEmpty()
            ? NetFormatUtil::ipToAddressText(conn.remoteIp, conn.isIPv6)
            : hostText;

    if (conn.inbound) {
        address += QString(" %1 ").arg(QChar(0x2192)) // the right arrow
                + NetFormatUtil::ipToAddressText(conn.localIp, conn.isIPv6);
    }

    return ConnListModel::addressPortText(address, conn.targetPort(), conn.ipProto);
}

QString portText(quint16 port)
{
    const QString text = QString::number(port);
    const QString serviceName = NetUtil::serviceName(port);

    return (serviceName == text) ? text : textWithNote(text, serviceName);
}

QString protocolText(const Conn &conn)
{
    const QString text = NetUtil::protocolName(conn.ipProto);
    const quint16 port = conn.targetPort();

    return (port == 0) ? text : text + ' ' + portText(port);
}

// A long text is clipped instead of widening the window, the next widget follows a short one
QLabel *createClippedLabel()
{
    auto c = ControlUtil::createLabel();
    c->setTextFormat(Qt::PlainText); // the host names are from the network
    c->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    c->setMinimumWidth(1);
    return c;
}

// As the other buttons of the row
void setupRowButton(AllowTimeButton *bt)
{
    bt->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bt->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
}

}

ProgPendingPage::ProgPendingPage(ProgramEditController *ctrl, QWidget *parent) :
    ProgBasePage(ctrl, parent)
{
    setupUi();
    setupTimeoutAnimation();
    setupModel();
    setupPathCheckers();

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &ProgPendingPage::updateCard);
}

void ProgPendingPage::setConnsActions(QAction *pendingConns, QAction *conns)
{
    m_headerButtons->setConnsActions(pendingConns, conns);
}

void ProgPendingPage::moveToPending()
{
    m_cards.moveToPending();

    m_replaceTimer.start();

    updateCard();
}

void ProgPendingPage::setAppAskedConnsDecided()
{
    setConnsDecided(m_cards.appAskedConnIds());
}

void ProgPendingPage::onPageInitialize(const App &app)
{
    if (m_connListModel->connApp() != app.connApp()) {
        // Another program's card isn't kept
        m_cards.clear();

        // The same path's former answer may be outdated
        m_pathChecker->setPath({});
        m_childPathChecker->setPath({});

        m_connListModel->loadApp(app);

        m_replaceTimer.start();
    }

    updateCard();
}

void ProgPendingPage::onRetranslateUi()
{
    m_btEdit->setToolTip(tr("Edit Program"));

    m_fileSignatureField->retranslateUi();
    m_virusTotalField->retranslateUi();
    m_suspiciousFileField->retranslateUi();
    m_childSuspiciousFileField->retranslateUi();

    m_labelProcess->setText(tr("Process:"));
    m_labelPid->setToolTip(tr("Process ID"));
    m_labelAddress->setText(tr("Address:"));
    m_btCopyAsFilter->setToolTip(tr("Copy as Filter"));

    m_btPrevious->setToolTip(tr("Previous"));
    m_labelIndex->setToolTip(tr("Paused Connections"));
    m_btNext->setToolTip(tr("Next"));

    m_btToggleConn->setText(tr("Connection"));
    m_btAllowConn->setText(tr("Allow once"));
    m_btAllowConn->setToolTip(tr("Allow only this paused connection"));
    m_btBlockConn->setText(tr("Block once"));
    m_btBlockConn->setToolTip(tr("Block only this paused connection"));
    m_btContinueConn->setText(tr("Continue"));
    m_btContinueConn->setToolTip(
            tr("Continue by the current rules: the still paused ones are blocked"));
    m_btAllowProcess->retranslateUi();
    m_btAddFilter->setText(tr("Add Filter"));
    m_btAddFilter->setToolTip(
            tr("Add a filter by the connection to the program's Network Filters"));

    updateProgramTitle();
    m_btAllow->retranslateUi(
            tr("Allow"), tr("Allow the program and save, or for the time by the menu"));
    m_btBlock->setText(tr("Block"));
    m_btBlock->setToolTip(tr("Block the program and save"));
    m_btRule->setText(tr("Rule"));
    m_btRule->setToolTip(tr("Add a Rule to the program, allow it and save"));
    m_labelRuleAsked->setText(
            tr("Asked by a Rule: the program's action doesn't decide the connection"));

    updateButtonsMinWidth();

    updateCard();
}

void ProgPendingPage::setupUi()
{
    // The focus isn't on a button: the window's key press doesn't decide the connection
    this->setFocusPolicy(Qt::ClickFocus);

    setupProgressTimeout();
    setupProgramGroupBox();

    auto layout = ControlUtil::createVLayout(/*margin=*/10);
    layout->setSpacing(10);
    layout->addLayout(setupHeaderLayout());
    layout->addWidget(ControlUtil::createSeparator());
    layout->addLayout(setupConnLayout());
    layout->addWidget(m_progressTimeout);
    layout->addWidget(m_gbProgram);
    layout->addLayout(setupConnGroupLayout());
    layout->addStretch();

    this->setLayout(layout);
}

QLayout *ProgPendingPage::setupHeaderLayout()
{
    m_labelIcon = ControlUtil::createIconLabel(appIconSize);

    auto nameLayout = setupNameLayout();
    auto fileLayout = setupFileLayout();

    m_suspiciousFileField = new SuspiciousFileField();

    // The icon is centered by the name and signature
    auto layout = new QGridLayout();
    layout->setVerticalSpacing(2);
    layout->addWidget(m_labelIcon, 0, 0, 2, 1, Qt::AlignVCenter);
    layout->addLayout(nameLayout, 0, 1);
    layout->addLayout(fileLayout, 1, 1);
    layout->addWidget(m_suspiciousFileField, 2, 1);

    // The buttons below aren't moved by the info's late reading
    layout->setRowMinimumHeight(1, m_btEdit->sizeHint().height());

    return layout;
}

QLayout *ProgPendingPage::setupNameLayout()
{
    m_lineName = ControlUtil::createLineLabel();
    m_lineName->setObjectName("lineName");
    m_lineName->setFont(GuiUtil::fontBold());

    // Edit Program
    m_btEdit =
            ControlUtil::createIconToolButton(":/icons/pencil.png", [&] { emit editRequested(); });
    m_btEdit->setObjectName("btEdit");

    // Header buttons
    m_headerButtons = new ProgHeaderButtons();
    m_headerButtons->addPageButton(m_btEdit);

    return ControlUtil::createHLayoutByWidgets({ m_lineName, m_headerButtons }, /*margin=*/0);
}

// As the publisher's row of the General page
QLayout *ProgPendingPage::setupFileLayout()
{
    m_fileSignatureField = new FileSignatureField();

    // Once: the same file's result stays, when the program is initialized again
    m_virusTotalField = new VirusTotalField();
    m_virusTotalField->initialize(ctrl()->autoCheckVirusTotal());

    auto layout = ControlUtil::createRowLayout(m_fileSignatureField, m_virusTotalField);
    layout->setSpacing(2);

    return layout;
}

QLayout *ProgPendingPage::setupConnLayout()
{
    m_labelProcess = ControlUtil::createLabel();
    m_labelAddress = ControlUtil::createLabel();

    m_childSuspiciousFileField = new SuspiciousFileField();
    m_childSuspiciousFileField->setObjectName("childSuspiciousFileField");
    m_childSuspiciousFileField->setChildProcess(true);

    auto layout = new QGridLayout();
    layout->addWidget(m_childSuspiciousFileField, 0, 0, 1, 2);
    layout->addWidget(m_labelProcess, 1, 0);
    layout->addLayout(setupProcessLayout(), 1, 1);
    layout->addWidget(m_labelAddress, 2, 0);
    layout->addLayout(setupAddressLayout(), 2, 1);

    // The buttons below aren't moved by the second card
    layout->setRowMinimumHeight(2, m_btNext->sizeHint().height());

    return layout;
}

QLayout *ProgPendingPage::setupProcessLayout()
{
    m_linePath = ControlUtil::createLineLabel();
    m_linePath->setObjectName("linePath");

    m_labelPid = ControlUtil::createLabel();
    m_labelPid->setObjectName("labelPid");

    // The PID follows the text: isn't clipped with a long path
    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_linePath, m_labelPid, /*stretch*/ nullptr }, /*margin=*/0);
    layout->setStretchFactor(m_linePath, 1);
    layout->setSpacing(lineSpacing);

    return layout;
}

QLayout *ProgPendingPage::setupAddressLayout()
{
    m_labelDirection = ControlUtil::createIconLabel(connIconSize);
    m_labelDirection->setObjectName("labelDirection");

    m_labelConn = createClippedLabel();
    m_labelConn->setObjectName("labelConn");

    m_labelCountry = ControlUtil::createIconLabel(connIconSize);
    m_labelCountry->setObjectName("labelCountry");

    m_btCopyAsFilter =
            ControlUtil::createIconToolButton(":/icons/page_copy.png", [&] { copyAsFilter(); });
    m_btCopyAsFilter->setObjectName("btCopyAsFilter");
    m_btCopyAsFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_C);

    // The country follows the text
    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_labelDirection, m_labelConn, m_labelCountry, /*stretch*/ nullptr }, /*margin=*/0);
    layout->setStretchFactor(m_labelConn, 1);
    layout->setSpacing(textSpacing);
    layout->insertSpacing(layout->indexOf(m_labelCountry), countrySpacing);
    layout->addSpacing(addressButtonsMargin);
    layout->addWidget(m_btCopyAsFilter);
    layout->addLayout(setupMoveLayout());

    return layout;
}

QLayout *ProgPendingPage::setupMoveLayout()
{
    m_btPrevious = createMoveButton(Qt::LeftArrow, -1);
    m_btPrevious->setObjectName("btPrevious");

    m_labelIndex = ControlUtil::createLabel();
    m_labelIndex->setObjectName("labelIndex");

    m_btNext = createMoveButton(Qt::RightArrow, 1);
    m_btNext->setObjectName("btNext");

    return ControlUtil::createHLayoutByWidgets(
            { m_btPrevious, m_labelIndex, m_btNext }, /*margin=*/0);
}

QToolButton *ProgPendingPage::createMoveButton(Qt::ArrowType arrowType, int offset)
{
    auto bt = ControlUtil::createIconToolButton(QString(), [this, offset] { moveCard(offset); });
    bt->setArrowType(arrowType);

    return bt;
}

void ProgPendingPage::setupProgressTimeout()
{
    m_progressTimeout = new QProgressBar();
    m_progressTimeout->setObjectName("progressTimeout");
    m_progressTimeout->setTextVisible(false);
    m_progressTimeout->setFixedHeight(6);
}

QLayout *ProgPendingPage::setupConnGroupLayout()
{
    // The group's title, when it may be hidden
    m_btToggleConn = ControlUtil::createFlatToolButton(QString(), [&] { toggleConnGroupBox(); });
    m_btToggleConn->setObjectName("btToggleConn");

    setupConnGroupBox();

    auto layout = ControlUtil::createVLayout();
    layout->setSpacing(2);
    layout->addWidget(m_btToggleConn, 0, Qt::AlignLeft);
    layout->addWidget(m_gbConn);

    return layout;
}

void ProgPendingPage::setupConnGroupBox()
{
    setupConnButtons();

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btAllowConn, m_btBlockConn, m_btContinueConn, m_btAllowProcess, m_btAddFilter,
                    /*stretch*/ nullptr },
            buttonsMargin);
    layout->setSpacing(buttonsSpacing);

    m_gbConn = new QGroupBox();
    m_gbConn->setLayout(layout);
}

void ProgPendingPage::setupConnButtons()
{
    m_btAllowConn = ControlUtil::createButton(
            ":/icons/accept.png", [&] { decideConns(PendingConnManager::ConnAllow); });
    m_btAllowConn->setObjectName("btAllowConn");

    m_btBlockConn = ControlUtil::createButton(
            ":/icons/deny.png", [&] { decideConns(PendingConnManager::ConnBlock); });
    m_btBlockConn->setObjectName("btBlockConn");

    m_btContinueConn = ControlUtil::createButton(":/icons/arrow_refresh_small.png",
            [&] { decideConns(PendingConnManager::ConnContinue); });
    m_btContinueConn->setObjectName("btContinueConn");

    m_btAllowProcess = new AllowProcessButton();
    m_btAllowProcess->setObjectName("btAllowProcess");
    setupRowButton(m_btAllowProcess);

    connect(m_btAllowProcess, &AllowProcessButton::allowRequested, this,
            &ProgPendingPage::allowProcess);

    m_btAddFilter = ControlUtil::createButton(":/icons/filter_add.png",
            [&] { emit addFilterRequested(m_cards.current().connRow()); });
    m_btAddFilter->setObjectName("btAddFilter");
}

void ProgPendingPage::setupProgramGroupBox()
{
    setupProgramButtons();

    auto buttonsLayout = ControlUtil::createHLayoutByWidgets(
            { m_btAllow, m_btBlock, m_btRule, /*stretch*/ nullptr }, /*margin=*/0);

    buttonsLayout->setSpacing(buttonsSpacing);

    auto layout = ControlUtil::createVLayout(buttonsMargin);
    layout->addLayout(buttonsLayout);
    layout->addWidget(m_labelRuleAsked);

    m_gbProgram = new QGroupBox();
    m_gbProgram->setLayout(layout);
}

void ProgPendingPage::setupProgramButtons()
{
    setupAllowButton();

    m_btBlock =
            ControlUtil::createButton(":/icons/deny.png", [&] { requestAction(App::ActionBlock); });
    m_btBlock->setObjectName("btBlock");

    m_btRule = ControlUtil::createButton(":/icons/script.png", [&] { selectRuleDialog(); });
    m_btRule->setObjectName("btRule");

    m_labelRuleAsked = ControlUtil::createWordWrapLabel();
    m_labelRuleAsked->setObjectName("labelRuleAsked");
}

void ProgPendingPage::setupAllowButton()
{
    // The program's timer is in minutes
    m_btAllow = new AllowTimeButton(/*minSeconds=*/60);
    m_btAllow->setObjectName("btAllow");
    m_btAllow->setIcon(IconCache::icon(":/icons/accept.png"));
    setupRowButton(m_btAllow);

    connect(m_btAllow, &AllowTimeButton::allowRequested, this, &ProgPendingPage::requestAllow);
}

void ProgPendingPage::setupTimeoutAnimation()
{
    m_timeoutAnimation = new GraphAnimation(this);

    connect(m_timeoutAnimation, &GraphAnimation::valueChanged, this,
            [&](double value) { m_progressTimeout->setValue(qRound(value)); });
}

void ProgPendingPage::setupModel()
{
    m_connListModel = new AppPendingConnSearchModel(this);
    m_connListModel->initialize();

    connect(m_connListModel, &QAbstractItemModel::modelReset, this, &ProgPendingPage::updateCards);
    connect(m_connListModel, &QAbstractItemModel::rowsRemoved, this, &ProgPendingPage::updateCards);
    // After the rows' inserting too: their timeouts are updated
    connect(m_connListModel, &QAbstractItemModel::dataChanged, this, &ProgPendingPage::updateCards);
}

void ProgPendingPage::setupPathCheckers()
{
    m_pathChecker = createPathChecker(m_suspiciousFileField);
    m_childPathChecker = createPathChecker(m_childSuspiciousFileField);
}

AppPathChecker *ProgPendingPage::createPathChecker(SuspiciousFileField *field)
{
    // The path isn't typed
    auto pathChecker = new AppPathChecker(&AppInfoUtil::pathInfo, /*typingInterval=*/0, this);

    connect(pathChecker, &AppPathChecker::pathChecked, this,
            [=, this] { onPathChecked(*pathChecker, field); });

    return pathChecker;
}

void ProgPendingPage::copyAsFilter()
{
    FilterLineText line;
    line.addConnAddresses(m_cards.current().connRow());

    GuiUtil::setClipboardData(line.text());
}

void ProgPendingPage::selectRuleDialog()
{
    auto rulesDialog = RulesWindow::showRulesDialog(Rule::assignedRuleTypes(), this);

    connect(rulesDialog, &RulesWindow::ruleSelected, this,
            [&](const RuleRow &ruleRow) { emit ruleRequested(ruleRow); });
}

void ProgPendingPage::updateButtonsMinWidth()
{
    for (const auto groupBox : { m_gbConn, m_gbProgram }) {
        for (auto button : groupBox->findChildren<QAbstractButton *>()) {
            // The long translations may be squeezed to the window's width
            const bool isShort = button->sizeHint().width() < buttonMinWidth;

            button->setMinimumWidth(isShort ? buttonMinWidth : 0);
        }
    }
}

void ProgPendingPage::updateProgramTitle()
{
    QString title = tr("Program");

    // The Ask action is replaced by the group's buttons only
    if (app().action() == App::ActionAsk) {
        title += ": " + ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK);
    }

    m_gbProgram->setTitle(title);
}

void ProgPendingPage::updateCards()
{
    QVector<ConnRow> connRows;

    // The last connections are listed first
    for (int row = m_connListModel->rowCount() - 1; row >= 0; --row) {
        if (m_connListModel->isConnPending(row)) {
            connRows.append(m_connListModel->connRowAt(row));
        }
    }

    m_cards.setConns(connRows);

    updateCard();

    emit connsChanged();
}

void ProgPendingPage::updateCard()
{
    const auto card = m_cards.current();
    if (card.isNull())
        return;

    updateCardProgram(card);
    updateCardProcess(card);
    updateCardConn(card);
    updateCardStatus(card);
    updateCardButtons(card);
    updateCardConnGroup(card);
}

void ProgPendingPage::updateCardProgram(const PendingConnCard &card)
{
    const auto conn = card.connRow();
    const App &app = this->app();

    // The child process's connection is decided by the inherited program
    const QString &appPath = conn.inheritAppPath.isEmpty() ? conn.appPath : conn.inheritAppPath;

    const AppInfo appInfo = appInfoCache()->appInfo(appPath, /*withSign=*/true);
    const QString toolTip = appToolTip(appPathText(app, appPath), appInfo);

    m_labelIcon->setPixmap(appInfoCache()->appIcon(appPath).pixmap(appIconSize));
    m_labelIcon->setToolTip(toolTip);

    const QString appName = app.appName.isEmpty() ? appInfoCache()->appName(appPath) : app.appName;

    ControlUtil::updateLineText(m_lineName, appName);
    m_lineName->setToolTip(toolTip);

    updateCardFile(appPath, appInfo);

    updateProgramTitle();
}

void ProgPendingPage::updateCardFile(const QString &appPath, const AppInfo &appInfo)
{
    // The line labels' indent depends on the style
    const int textIndent = ControlUtil::lineEditTextIndent(m_lineName);

    m_fileSignatureField->setContentsMargins(textIndent, 0, 0, 0);
    m_fileSignatureField->setAppInfo(appInfo);

    const bool hasFile = appInfo.fileExists && FileUtil::isAppFile(appPath);

    m_virusTotalField->setAppInfo(appInfo, hasFile ? appPath : QString());

    m_suspiciousFileField->setContentsMargins(textIndent, 0, 0, 0);
    updateSuspiciousFile(m_pathChecker, m_suspiciousFileField, appPath);
}

void ProgPendingPage::updateCardProcess(const PendingConnCard &card)
{
    const auto conn = card.connRow();

    // The paths differ for a wildcard program's connections and a child process
    const QString pathText = appPathText(app(), conn.appPath);

    QString toolTip = pathText;
    if (!conn.inheritAppPath.isEmpty()) {
        toolTip = childToolTip(pathText, appInfoCache()->appInfo(conn.appPath, /*withSign=*/true));
    }

    ControlUtil::updateLineText(m_linePath, pathText);
    m_linePath->setToolTip(toolTip);
    m_linePath->setMaximumWidth(ControlUtil::lineEditTextWidth(m_linePath));

    m_labelPid->setText(QString("(%1)").arg(conn.pid));

    // A child process of the same program inherits its own path
    const bool isOtherFile = !conn.inheritAppPath.isEmpty() && conn.inheritAppPath != conn.appPath;

    updateSuspiciousFile(
            m_childPathChecker, m_childSuspiciousFileField, isOtherFile ? conn.appPath : QString());
}

void ProgPendingPage::updateSuspiciousFile(
        AppPathChecker *pathChecker, SuspiciousFileField *field, const QString &appPath)
{
    pathChecker->setPath(FileUtil::isAppFile(appPath) ? appPath : QString());
    field->setFile(*pathChecker);
}

void ProgPendingPage::updateCardConn(const PendingConnCard &card)
{
    const auto conn = card.connRow();

    m_labelDirection->setPixmap(
            IconCache::pixmap(ConnListModel::directionIconPath(conn.inbound), connIconSize));
    m_labelDirection->setToolTip(ConnListModel::directionText(conn.inbound));

    // The PTR name differs from the asked ones
    const bool isPtrName = card.hostNames().isEmpty() && !hostText(card).isEmpty();

    m_labelConn->setFont(isPtrName ? GuiUtil::fontItalic() : QFont());
    m_labelConn->setText(connText(card));
    m_labelConn->setToolTip(addressText(card) + '\n' + protocolText(conn));

    const QString countryIconPath = ConnListModel::countryIconPath(conn);

    m_labelCountry->setVisible(!countryIconPath.isEmpty());
    m_labelCountry->setPixmap(IconCache::pixmap(countryIconPath, connIconSize));
    m_labelCountry->setToolTip(ConnListModel::countryToolTip(conn));
}

void ProgPendingPage::updateCardStatus(const PendingConnCard &card)
{
    updateCardTimeout(card);

    const int count = m_cards.count();
    const bool hasOthers = (count > 1);

    m_btPrevious->setVisible(hasOthers);
    m_btPrevious->setEnabled(m_cards.canMove(-1));
    m_labelIndex->setVisible(hasOthers);
    m_labelIndex->setText(QString("%1/%2").arg(m_cards.currentIndex() + 1).arg(count));
    m_btNext->setVisible(hasOthers);
    m_btNext->setEnabled(m_cards.canMove(1));
}

void ProgPendingPage::updateCardTimeout(const PendingConnCard &card)
{
    const int row = card.connRow().row;

    const int totalMsecs = conf().askToConnectSeconds() * 1000;
    const int leftMsecs =
            card.pending ? int(qMin(m_connListModel->timeoutMsecs(row), qint64(totalMsecs))) : 0;

    m_progressTimeout->setMaximum(totalMsecs);
    m_progressTimeout->setToolTip(card.pending ? m_connListModel->timeoutText(row) : QString());

    // Restarted by each update of the timeouts: follows the system time
    m_timeoutAnimation->setDuration(leftMsecs);
    m_timeoutAnimation->start(leftMsecs, 0);
}

void ProgPendingPage::updateCardButtons(const PendingConnCard &card)
{
    const bool inbound = card.connRow().inbound;
    const bool appAsked = card.appAsked();

    // The connection asked by a Rule isn't decided by the program's action
    m_btAllow->setEnabled(appAsked);
    m_btBlock->setEnabled(appAsked);
    m_btRule->setEnabled(appAsked);
    m_labelRuleAsked->setVisible(!appAsked);

    // The inbound connection is decided by the filters only: continued
    m_btAllowConn->setVisible(!inbound);
    m_btAllowConn->setEnabled(card.pending);
    m_btBlockConn->setVisible(!inbound);
    m_btBlockConn->setEnabled(card.pending);
    m_btContinueConn->setVisible(inbound);
    m_btContinueConn->setEnabled(card.pending);

    m_btAllowProcess->setEnabled(card.pending);
}

void ProgPendingPage::updateCardConnGroup(const PendingConnCard &card)
{
    const bool appAsked = card.appAsked();

    // The connection asked by a Rule is decided by its buttons only
    const bool visible = (iniUser().progAlertWindowConnExpanded() || !appAsked);

    m_gbConn->setTitle(appAsked ? QString() : m_btToggleConn->text());
    m_gbConn->setVisible(visible);

    m_btToggleConn->setArrowType(visible ? Qt::UpArrow : Qt::DownArrow);
    m_btToggleConn->setVisible(appAsked);
}

void ProgPendingPage::toggleConnGroupBox()
{
    iniUser().setProgAlertWindowConnExpanded(!iniUser().progAlertWindowConnExpanded());

    updateCard();
}

void ProgPendingPage::onPathChecked(const AppPathChecker &pathChecker, SuspiciousFileField *field)
{
    const bool wasHidden = field->isHidden();

    field->setFile(pathChecker);

    // The buttons below are moved under the cursor
    if (wasHidden != field->isHidden()) {
        m_replaceTimer.start();
    }
}

void ProgPendingPage::moveCard(int offset)
{
    m_cards.move(offset);

    updateCard();
}

bool ProgPendingPage::canDecide() const
{
    // The double click's second one is of the replaced card
    return !m_replaceTimer.isValid()
            || m_replaceTimer.hasExpired(QApplication::doubleClickInterval());
}

void ProgPendingPage::requestAction(App::Action action)
{
    if (canDecide()) {
        emit actionRequested(action);
    }
}

void ProgPendingPage::requestAllow(quint32 seconds)
{
    if (seconds == 0) {
        requestAction(App::ActionAllow);
    } else if (canDecide()) {
        emit timedAllowRequested(seconds / 60);
    }
}

void ProgPendingPage::decideConns(PendingConnManager::ConnDecision decision)
{
    if (!canDecide())
        return;

    const auto connIds = m_cards.current().connIds();

    onConnsDecided(pendingConnManager()->decideConns(connIds, decision));
}

void ProgPendingPage::allowProcess(quint32 seconds)
{
    if (!canDecide())
        return;

    const quint32 pid = m_cards.current().connRow().pid;

    if (pendingConnManager()->allowProcess(pid, seconds)) {
        onConnsDecided(m_cards.processConnIds(pid));
    }
}

void ProgPendingPage::onConnsDecided(const QVector<qint64> &connIds)
{
    if (connIds.isEmpty())
        return;

    setConnsDecided(connIds);

    if (m_cards.count() == 0) {
        emit allConnsDecided();
    }
}

void ProgPendingPage::setConnsDecided(const QVector<qint64> &connIds)
{
    m_cards.setDecided(connIds);

    m_replaceTimer.start();

    updateCard();
}
