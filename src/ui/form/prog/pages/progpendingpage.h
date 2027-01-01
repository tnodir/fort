#ifndef PROGPENDINGPAGE_H
#define PROGPENDINGPAGE_H

#include <conf/app.h>
#include <form/controls/clickguard.h>
#include <model/pendingconncards.h>
#include <stat/pendingconnmanager.h>

#include "progbasepage.h"

QT_FORWARD_DECLARE_CLASS(QGroupBox)
QT_FORWARD_DECLARE_CLASS(QProgressBar)

class AllowProcessButton;
class AllowTimeButton;
class AppInfo;
class AppPathChecker;
class AppPendingConnSearchModel;
class FileSignatureField;
class GraphAnimation;
class ProgHeaderButtons;
class SuspiciousFileField;
class VirusTotalField;

// The Program's paused connections shown one by one to decide them or the Program
class ProgPendingPage : public ProgBasePage
{
    Q_OBJECT

public:
    explicit ProgPendingPage(ProgramEditController *ctrl, QWidget *parent = nullptr);

    bool hasPendingConns() const { return m_cards.hasPending(); }

    // The program's saving doesn't decide them
    bool hasRuleAskedConns() const { return m_cards.hasRuleAskedPending(); }

    void setConnsActions(QAction *pendingConns, QAction *conns);

    // The no longer paused connection is replaced by a paused one
    void moveToPending();

    // By the program's saving
    void setAppAskedConnsDecided();

signals:
    void connsChanged();
    void allConnsDecided();

    void editRequested();
    void actionRequested(App::Action action);
    void timedAllowRequested(int minutes);
    void ruleRequested(const Rule &rule);
    void addFilterRequested(const Conn &conn);

protected slots:
    void onPageInitialize(const App &app) override;

    void onRetranslateUi() override;

private:
    void setupUi();
    QLayout *setupHeaderLayout();
    QLayout *setupNameLayout();
    QLayout *setupFileLayout();
    QLayout *setupConnLayout();
    QLayout *setupProcessLayout();
    QLayout *setupAddressLayout();
    QLayout *setupMoveLayout();
    QToolButton *createMoveButton(Qt::ArrowType arrowType, int offset);
    void setupProgressTimeout();
    QLayout *setupConnGroupLayout();
    void setupConnGroupBox();
    void setupConnButtons();
    void setupProgramGroupBox();
    void setupProgramButtons();
    void setupAllowButton();
    void setupTimeoutAnimation();
    void setupModel();
    void setupPathCheckers();
    AppPathChecker *createPathChecker(SuspiciousFileField *field);

    void copyAsFilter();

    void selectRuleDialog();

    void updateButtonsMinWidth();
    void updateProgramTitle();

    void updateCards();
    void updateCard();
    void updateCardProgram(const PendingConnCard &card);
    void updateCardFile(const QString &appPath, const AppInfo &appInfo);
    void updateCardProcess(const PendingConnCard &card);
    void updateSuspiciousFile(
            AppPathChecker *pathChecker, SuspiciousFileField *field, const QString &appPath);
    void updateCardConn(const PendingConnCard &card);
    void updateCardStatus(const PendingConnCard &card);
    void updateCardTimeout(const PendingConnCard &card);
    void updateCardButtons(const PendingConnCard &card);
    void updateCardConnGroup(const PendingConnCard &card);

    void toggleConnGroupBox();

    void onPathChecked(const AppPathChecker &pathChecker, SuspiciousFileField *field);

    void moveCard(int offset);

    bool canDecide() const;

    void requestAction(App::Action action);
    void requestAllow(quint32 seconds);
    void decideConns(PendingConnManager::ConnDecision decision);
    void allowProcess(quint32 seconds);
    void onConnsDecided(const QVector<qint64> &connIds);
    void setConnsDecided(const QVector<qint64> &connIds);

private:
    AppPendingConnSearchModel *m_connListModel = nullptr;
    AppPathChecker *m_pathChecker = nullptr;
    AppPathChecker *m_childPathChecker = nullptr;

    QLabel *m_labelIcon = nullptr;
    QLineEdit *m_lineName = nullptr;
    QToolButton *m_btEdit = nullptr;
    ProgHeaderButtons *m_headerButtons = nullptr;

    FileSignatureField *m_fileSignatureField = nullptr;
    VirusTotalField *m_virusTotalField = nullptr;
    SuspiciousFileField *m_suspiciousFileField = nullptr;

    QLabel *m_labelProcess = nullptr;
    QLineEdit *m_linePath = nullptr;
    QLabel *m_labelPid = nullptr;
    SuspiciousFileField *m_childSuspiciousFileField = nullptr;

    QLabel *m_labelAddress = nullptr;
    QLabel *m_labelDirection = nullptr;
    QLabel *m_labelConn = nullptr;
    QLabel *m_labelCountry = nullptr;
    QToolButton *m_btCopyAsFilter = nullptr;

    QToolButton *m_btPrevious = nullptr;
    QLabel *m_labelIndex = nullptr;
    QToolButton *m_btNext = nullptr;
    QProgressBar *m_progressTimeout = nullptr;
    GraphAnimation *m_timeoutAnimation = nullptr;

    QToolButton *m_btToggleConn = nullptr;
    QGroupBox *m_gbConn = nullptr;
    QPushButton *m_btAllowConn = nullptr;
    QPushButton *m_btBlockConn = nullptr;
    QPushButton *m_btContinueConn = nullptr;
    AllowProcessButton *m_btAllowProcess = nullptr;
    QPushButton *m_btAddFilter = nullptr;

    QGroupBox *m_gbProgram = nullptr;
    AllowTimeButton *m_btAllow = nullptr;
    QPushButton *m_btBlock = nullptr;
    QPushButton *m_btRule = nullptr;
    QLabel *m_labelRuleAsked = nullptr;

    // Since the card's replacing by a decision or another program, or the tabs' one by the card,
    // or the buttons' moving by the file's late check
    ClickGuard m_clickGuard;

    PendingConnCards m_cards;
};

#endif // PROGPENDINGPAGE_H
