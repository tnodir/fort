#include "filtereditdialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <common/fortconf.h>

#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/selector/icmpselector.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connlistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confbuffer.h>
#include <util/conf/confutil.h>
#include <util/conf/filterline.h>
#include <util/conf/ruletextparser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/net/actionrange.h>
#include <util/net/arearange.h>
#include <util/net/dirrange.h>
#include <util/textareautil.h>

using namespace Fort;

namespace {

// By the Direction check box's index
const QStringList directionNames = {
    DirRange::directionName(/*inbound=*/true),
    DirRange::directionName(/*inbound=*/false),
};

// By the Protocol check box's index
const QStringList protocolNames = { "TCP", "UDP", "ICMP", "ICMPv6" };

// By the Area check box's index
const QStringList areaNames = {
    AreaRange::areaName(FORT_RULE_FILTER_AREA_LOCALHOST),
    AreaRange::areaName(FORT_RULE_FILTER_AREA_LAN),
    AreaRange::areaName(FORT_RULE_FILTER_AREA_INET),
};

// By the Option check box's index
const QStringList optionNames = { "Log", "NoLog", "Alert" };

int indexOfValue(const QStringList &values, const QString &value)
{
    for (int i = 0, n = values.size(); i < n; ++i) {
        if (values[i].compare(value, Qt::CaseInsensitive) == 0)
            return i;
    }

    return -1;
}

// The checked boxes' names by their indexes, e.g. "Log, Alert"
QString checkedNames(const QList<QCheckBox *> &checkBoxes, const QStringList &names)
{
    QStringList values;

    for (int i = 0, n = checkBoxes.size(); i < n; ++i) {
        if (checkBoxes[i]->isChecked()) {
            values << names[i];
        }
    }

    return values.join(", ");
}

// Checks the boxes by their names in the values, returns the other values
QStringList setCheckedNames(
        const QList<QCheckBox *> &checkBoxes, const QStringList &names, QStringList values)
{
    for (int i = 0, n = checkBoxes.size(); i < n; ++i) {
        const int index = indexOfValue(values, names[i]);

        checkBoxes[i]->setChecked(index >= 0);

        if (index >= 0) {
            values.removeAt(index);
        }
    }

    return values;
}

bool filterIsNot(const RuleFilter *filter)
{
    return filter && filter->isNot;
}

void addEditFilter(FilterLineText &line, qint8 type, QToolButton *btNot, LineEdit *edit)
{
    line.addFilter(type, edit->text().trimmed(), btNot->isChecked());
}

void addIcmpEditFilter(FilterLineText &line, bool isCode, QToolButton *btNot, LineEdit *edit)
{
    line.addIcmpFilter(isCode, edit->text().trimmed(), btNot->isChecked());
}

void setEditFilter(QToolButton *btNot, LineEdit *edit, const RuleFilter *filter)
{
    btNot->setChecked(filterIsNot(filter));
    edit->setStartText(FilterLine::joinValues(filter, u", "));
}

// "=Local_IP": the local value equals the remote one, instead of the edit's values
void addEqualFilter(FilterLineText &line, qint8 type, QToolButton *btNot)
{
    line.addFilter(type, QString(), btNot->isChecked(), /*isEqual=*/true);
}

void setEqualEditFilter(
        QToolButton *btNot, QToolButton *btEqual, LineEdit *edit, const RuleFilter *filter)
{
    setEditFilter(btNot, edit, filter);
    btEqual->setChecked(filter && filter->equalValues);
}

// The area's lines are the values with their comments, kept as written
void addAreaFilter(FilterLineText &line, qint8 type, QToolButton *btNot, PlainTextEdit *area)
{
    line.addFilter(type, area->toPlainText().trimmed(), btNot->isChecked());
}

void setAreaFilter(QToolButton *btNot, PlainTextEdit *area, const RuleFilter *filter)
{
    btNot->setChecked(filterIsNot(filter));

    const QSignalBlocker blocker(area); // textChanged() isn't by the user only

    area->setText(FilterLine::valuesLines(filter));
}

// A line of the filters, as copied: its values may be on their own lines, but not the ";" line,
// which separates the Program's filters
bool isLineOfFilters(const QString &text)
{
    if (ConfUtil::hasAppFiltersSeparator(text))
        return false;

    FilterLine line(text);
    line.parse();

    return line.isSingleLine();
}

constexpr quint32 typeBit(qint8 type)
{
    return 1u << type;
}

inline constexpr quint32 noFieldTypes = typeBit(FORT_RULE_FILTER_TYPE_IP_VERSION)
        | typeBit(FORT_RULE_FILTER_TYPE_ZONES) | typeBit(FORT_RULE_FILTER_TYPE_PROFILE);

// With the "equal" button
inline constexpr quint32 equalFieldTypes =
        typeBit(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS) | typeBit(FORT_RULE_FILTER_TYPE_LOCAL_PORT);

// Without the "not" button
inline constexpr quint32 plainFieldTypes =
        typeBit(FORT_RULE_FILTER_TYPE_ACTION) | typeBit(FORT_RULE_FILTER_TYPE_OPTION);

bool isFieldFilter(const RuleFilter &filter)
{
    const quint32 type = typeBit(filter.type);

    if ((type & noFieldTypes) != 0)
        return false;

    if (filter.equalValues && (type & equalFieldTypes) == 0)
        return false;

    if (filter.isNot && (type & plainFieldTypes) != 0)
        return false;

    // The only action is selected
    return filter.type != FORT_RULE_FILTER_TYPE_ACTION || filter.values.size() == 1;
}

// The first filter without a field for it
const RuleFilter *findNoFieldFilter(const FilterLine &line)
{
    if (const RuleFilter *filter = line.extraFilter())
        return filter;

    for (qint8 type = 0; type < FORT_RULE_FILTER_TYPE_PORT_TCP; ++type) {
        const RuleFilter *filter = line.filter(type);
        if (filter && !isFieldFilter(*filter))
            return filter;
    }

    return nullptr;
}

// e.g. "!Zones(1)"
QString shortFilterText(const RuleFilter &filter)
{
    constexpr int maxLength = 100;

    if (filter.isTypeList())
        return "{ }";

    FilterLineText line;
    line.addFilter(
            filter.type, FilterLine::joinValues(&filter, u", "), filter.isNot, filter.equalValues);

    const QString text = line.text();

    return (text.size() > maxLength) ? text.left(maxLength) + QChar(0x2026) /* … */ : text;
}

// The fields' filters for e.g. "tcp(443)": "Proto(TCP):Port(443)"
QString portFieldsText(const FilterLine &line, const RuleFilter &filter)
{
    const bool isTcp = (filter.type == FORT_RULE_FILTER_TYPE_PORT_TCP);
    const bool isUdp = (filter.type == FORT_RULE_FILTER_TYPE_PORT_UDP);
    const bool isPort = (isTcp || isUdp);

    if (!isPort || filter.isNot)
        return {};

    if (line.filter(FORT_RULE_FILTER_TYPE_PROTOCOL) || line.filter(FORT_RULE_FILTER_TYPE_PORT))
        return {};

    // No field for the equal ports of "=Port", but for the same "=Local_Port"
    const qint8 portType =
            filter.equalValues ? FORT_RULE_FILTER_TYPE_LOCAL_PORT : FORT_RULE_FILTER_TYPE_PORT;

    FilterLineText text;
    text.addFilter(FORT_RULE_FILTER_TYPE_PROTOCOL, isTcp ? "TCP" : "UDP");
    text.addFilter(
            portType, FilterLine::joinValues(&filter, u", "), /*isNot=*/false, filter.equalValues);

    return text.text();
}

void showErrorMessage(const QString &errorMessage)
{
    windowManager()->showErrorBox(errorMessage, FilterEditDialog::tr("Filter Configuration Error"));
}
}

FilterEditDialog::FilterEditDialog(bool isRuleFilter, QWidget *parent) :
    QDialog(parent), m_isRuleFilter(isRuleFilter)
{
    setupUi();
}

void FilterEditDialog::initialize(const FilterLineText &lineText, int row)
{
    m_row = row;

    retranslateUi();

    // The new Program's filter allows
    const bool isNewProgramFilter = lineText.isEmpty() && !isRuleFilter();

    const FilterLineText startText = isNewProgramFilter ? FilterLineText("Act(Allow)") : lineText;

    setFilterLine(startText);

    m_editRemoteIps->setFocus();
}

void FilterEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelAction->setText(tr("Action:"));
    m_rbRuleAction->setText(tr("By Rule"));
    m_rbRuleAction->setToolTip(tr("The Rule's action is applied"));
    m_rbAllow->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW));
    m_rbBlock->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_BLOCK));
    m_rbAsk->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK));
    m_rbAsk->setToolTip(tr("Ask to Connect: pause the connection till the user's decision"));
    m_rbDrop->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_DROP));
    m_rbDrop->setToolTip(tr("Block silently, without a response"));

    m_labelDirection->setText(tr("Direction:"));
    m_cbDirectionIn->setText(tr("Inbound"));
    m_cbDirectionOut->setText(tr("Outbound"));

    retranslateNotButtons();

    const QString anyText = tr("Any");

    m_labelProtocols->setText(tr("Protocol:"));

    m_labelAreas->setText(tr("Area:"));
    m_cbAreaLocalhost->setText(tr("Localhost"));
    m_cbAreaLan->setText(tr("LAN"));
    m_cbAreaLan->setToolTip(tr("LAN: by the \"Local Area Network\" addresses in Options"));
    m_cbAreaInet->setText(tr("Internet"));

    m_labelCountries->setText(tr("Country:"));
    m_editCountries->setPlaceholderText(anyText + ": FR, KZ");
    m_editCountries->setToolTip(tr("Two-letter codes of the remote addresses' countries"
                                   " (ISO 3166-1 alpha-2);\n"
                                   "XL: local network, ZZ: unknown"));

    m_labelHosts->setText(tr("Host:"));
    m_btHostsClear->setToolTip(tr("Clear"));
    m_editHosts->setPlaceholderText(anyText + ":\n# " + tr("The name only") + "\nexample.com\n# "
            + tr("Its subdomains") + "\n*.example.com\n# " + tr("The name and its subdomains")
            + "\n.example.com\n# " + tr("A mask in the name") + "\nads*.example.com");
    m_labelRemoteIps->setText(tr("Remote IP:"));
    m_btRemoteIpsClear->setToolTip(tr("Clear"));
    m_editRemoteIps->setPlaceholderText(
            anyText + ":\n1.1.1.1\n10.0.0.0/8\n1.1.1.1-8.8.8.8\n[::1]\n[fe80::]/10");
    m_labelRemotePorts->setText(tr("Remote Port:"));
    m_editRemotePorts->setPlaceholderText(anyText + ": 53, 80-8080");
    m_labelPaths->setText(tr("Process Path:"));
    m_editPaths->setPlaceholderText(anyText + ": **\\ssh.exe, **\\tools\\**");
    m_editPaths->setToolTip(tr("The connection's process's own path, also of a Program's child"
                               " process;\n* within a folder, ** across folders;\n"
                               "a path with spaces or symbols in quotes")
            + ":\n\"C:\\Program Files (x86)\\App\\*.exe\"");
    m_labelLocalIps->setText(tr("Local IP:"));
    m_editLocalIps->setPlaceholderText(anyText);
    m_btLocalIpsEqual->setToolTip(tr("Equal to the Remote IP"));
    m_labelLocalPorts->setText(tr("Local Port:"));
    m_editLocalPorts->setPlaceholderText(anyText);
    m_btLocalPortsEqual->setToolTip(tr("Equal to the Remote Port"));

    m_labelIcmpTypes->setText(tr("ICMP Type:"));
    m_icmpTypes->lineEdit()->setPlaceholderText(anyText + ": 0, 8, 13-14");
    m_labelIcmpCodes->setText(tr("ICMP Code:"));
    m_icmpCodes->lineEdit()->setPlaceholderText(anyText + ": 0-3");

    m_labelOptions->setText(tr("Options:"));
    m_cbOptionLog->setText(tr("Log"));
    m_cbOptionLog->setToolTip(tr("Collect the connection, even if the Rule doesn't"));
    m_cbOptionNoLog->setText(tr("No Log"));
    m_cbOptionNoLog->setToolTip(tr("Don't collect the connection"));
    m_cbOptionAlert->setText(tr("Alert"));
    m_cbOptionAlert->setToolTip(
            tr("Collect the connection as alerted, also with \"Alerted only\""));

    m_gbText->setTitle(tr("Text"));
    m_btCopyText->setToolTip(tr("Copy Text"));
    m_btPasteText->setToolTip(tr("Paste Text"));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(isEmpty() ? tr("Add Filter") : tr("Edit Filter"));
}

void FilterEditDialog::retranslateNotButtons()
{
    const QString toolTip = tr("All, except these");

    for (QToolButton *bt : { m_btDirectionNot, m_btProtocolsNot, m_btAreasNot, m_btCountriesNot,
                 m_btHostsNot, m_btRemoteIpsNot, m_btRemotePortsNot, m_btPathsNot, m_btLocalIpsNot,
                 m_btLocalPortsNot, m_btIcmpTypesNot, m_btIcmpCodesNot }) {
        bt->setToolTip(toolTip);
    }
}

void FilterEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/filter.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "filter-dialog");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(450);
    this->resize(500, 600);
    new DialogSizeKeeper(this, IniUser::filterEditDialogGroup());
}

QLayout *FilterEditDialog::setupMainLayout()
{
    // Form Layout
    auto formLayout = setupFormLayout();

    // Text
    setupTextBox();

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(ControlUtil::createScrollLayout(formLayout), 1);
    layout->addWidget(m_gbText);
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *FilterEditDialog::setupFormLayout()
{
    auto layout = new QFormLayout();
    layout->setHorizontalSpacing(10);

    // Action
    auto actionsLayout = setupActionsLayout();

    layout->addRow("Action:", actionsLayout);
    m_labelAction = ControlUtil::formRowLabel(layout, actionsLayout);

    layout->addRow(ControlUtil::createHSeparator());

    setupDirectionProtocolRows(layout);

    layout->addRow(ControlUtil::createHSeparator());

    setupRemoteRows(layout);

    layout->addRow(ControlUtil::createHSeparator());

    setupLocalRows(layout);

    layout->addRow(ControlUtil::createHSeparator());

    // The ICMP's rows instead of the ports' ones
    setupIcmpRows(layout);

    m_separatorIcmp = ControlUtil::createHSeparator();
    layout->addRow(m_separatorIcmp);

    // Options
    auto optionsLayout = setupOptionsLayout();

    layout->addRow("Options:", optionsLayout);
    m_labelOptions = ControlUtil::formRowLabel(layout, optionsLayout);

    layout->addRow(ControlUtil::createHSeparator());

    return layout;
}

void FilterEditDialog::setupDirectionProtocolRows(QFormLayout *layout)
{
    // Direction
    m_btDirectionNot = createNotButton();
    m_btDirectionNot->setObjectName("btDirectionNot");

    m_cbDirectionIn = createFieldCheckBox();
    m_cbDirectionIn->setObjectName("cbDirectionIn");
    m_cbDirectionIn->setIcon(IconCache::icon(ConnListModel::directionIconPath(/*inbound=*/true)));

    m_cbDirectionOut = createFieldCheckBox();
    m_cbDirectionOut->setObjectName("cbDirectionOut");
    m_cbDirectionOut->setIcon(IconCache::icon(ConnListModel::directionIconPath(/*inbound=*/false)));

    m_labelDirection = addWidgetsRow(layout, "Direction:",
            { m_btDirectionNot, m_cbDirectionIn, m_cbDirectionOut, /*stretch*/ nullptr });

    // Protocol
    m_btProtocolsNot = createNotButton();
    m_btProtocolsNot->setObjectName("btProtocolsNot");

    m_cbProtocolTcp = createFieldCheckBox();
    m_cbProtocolTcp->setObjectName("cbProtocolTcp");
    m_cbProtocolTcp->setText("TCP");

    m_cbProtocolUdp = createFieldCheckBox();
    m_cbProtocolUdp->setObjectName("cbProtocolUdp");
    m_cbProtocolUdp->setText("UDP");

    m_cbProtocolIcmp = createFieldCheckBox();
    m_cbProtocolIcmp->setObjectName("cbProtocolIcmp");
    m_cbProtocolIcmp->setText("ICMP");

    m_cbProtocolIcmp6 = createFieldCheckBox();
    m_cbProtocolIcmp6->setObjectName("cbProtocolIcmp6");
    m_cbProtocolIcmp6->setText("ICMPv6");

    m_editProtocols = createValuesEdit();
    m_editProtocols->setObjectName("editProtocols");
    m_editProtocols->setPlaceholderText("IGMP, 47, 50-51");

    m_labelProtocols = addWidgetsRow(layout, "Protocol:",
            { m_btProtocolsNot, m_cbProtocolTcp, m_cbProtocolUdp, m_cbProtocolIcmp,
                    m_cbProtocolIcmp6, m_editProtocols });
}

void FilterEditDialog::setupRemoteRows(QFormLayout *layout)
{
    // Area
    m_btAreasNot = createNotButton();
    m_btAreasNot->setObjectName("btAreasNot");
    m_cbAreaLocalhost = createFieldCheckBox();
    m_cbAreaLocalhost->setObjectName("cbAreaLocalhost");
    m_cbAreaLan = createFieldCheckBox();
    m_cbAreaLan->setObjectName("cbAreaLan");
    m_cbAreaInet = createFieldCheckBox();
    m_cbAreaInet->setObjectName("cbAreaInet");

    m_labelAreas = addWidgetsRow(layout, "Area:",
            { m_btAreasNot, m_cbAreaLocalhost, m_cbAreaLan, m_cbAreaInet, /*stretch*/ nullptr });

    // Country
    m_btCountriesNot = createNotButton();
    m_btCountriesNot->setObjectName("btCountriesNot");
    m_editCountries = createValuesEdit();
    m_editCountries->setObjectName("editCountries");

    m_labelCountries = addWidgetsRow(layout, "Country:", { m_btCountriesNot, m_editCountries });

    // Host
    m_btHostsNot = createNotButton();
    m_btHostsNot->setObjectName("btHostsNot");
    m_btHostsClear = ControlUtil::createClearButton([&] { TextAreaUtil::clearArea(m_editHosts); });
    m_btHostsClear->setObjectName("btHostsClear");
    m_editHosts = createValuesArea();
    m_editHosts->setObjectName("editHosts");

    m_labelHosts = addAreaRow(
            layout, "Host:", { m_btHostsNot, /*stretch*/ nullptr, m_btHostsClear }, m_editHosts);

    // Remote IP
    m_btRemoteIpsNot = createNotButton();
    m_btRemoteIpsNot->setObjectName("btRemoteIpsNot");
    m_btRemoteIpsClear =
            ControlUtil::createClearButton([&] { TextAreaUtil::clearArea(m_editRemoteIps); });
    m_btRemoteIpsClear->setObjectName("btRemoteIpsClear");
    m_editRemoteIps = createValuesArea();
    m_editRemoteIps->setObjectName("editRemoteIps");

    m_labelRemoteIps = addAreaRow(layout,
            "Remote IP:", { m_btRemoteIpsNot, /*stretch*/ nullptr, m_btRemoteIpsClear },
            m_editRemoteIps);

    // Remote Port
    m_btRemotePortsNot = createNotButton();
    m_btRemotePortsNot->setObjectName("btRemotePortsNot");
    m_editRemotePorts = createValuesEdit();
    m_editRemotePorts->setObjectName("editRemotePorts");

    m_labelRemotePorts =
            addWidgetsRow(layout, "Remote Port:", { m_btRemotePortsNot, m_editRemotePorts });
}

void FilterEditDialog::setupLocalRows(QFormLayout *layout)
{
    // Process Path
    m_btPathsNot = createNotButton();
    m_btPathsNot->setObjectName("btPathsNot");
    m_editPaths = createValuesEdit();
    m_editPaths->setObjectName("editPaths");

    m_labelPaths = addWidgetsRow(layout, "Process Path:", { m_btPathsNot, m_editPaths });

    // Local IP
    m_btLocalIpsNot = createNotButton();
    m_btLocalIpsNot->setObjectName("btLocalIpsNot");
    m_editLocalIps = createValuesEdit();
    m_editLocalIps->setObjectName("editLocalIps");
    m_btLocalIpsEqual = createEqualButton(m_editLocalIps);
    m_btLocalIpsEqual->setObjectName("btLocalIpsEqual");

    m_labelLocalIps = addWidgetsRow(
            layout, "Local IP:", { m_btLocalIpsNot, m_editLocalIps, m_btLocalIpsEqual });

    // Local Port
    m_btLocalPortsNot = createNotButton();
    m_btLocalPortsNot->setObjectName("btLocalPortsNot");
    m_editLocalPorts = createValuesEdit();
    m_editLocalPorts->setObjectName("editLocalPorts");
    m_btLocalPortsEqual = createEqualButton(m_editLocalPorts);
    m_btLocalPortsEqual->setObjectName("btLocalPortsEqual");

    m_labelLocalPorts = addWidgetsRow(
            layout, "Local Port:", { m_btLocalPortsNot, m_editLocalPorts, m_btLocalPortsEqual });
}

void FilterEditDialog::setupIcmpRows(QFormLayout *layout)
{
    // ICMP Type
    m_btIcmpTypesNot = createNotButton();
    m_btIcmpTypesNot->setObjectName("btIcmpTypesNot");
    m_icmpTypes = new IcmpSelector();
    m_icmpTypes->setObjectName("icmpTypes");

    connect(m_icmpTypes, &EditCombo::edited, this, &FilterEditDialog::updateTextByFields);

    m_labelIcmpTypes = addWidgetsRow(layout, "ICMP Type:", { m_btIcmpTypesNot, m_icmpTypes });

    // ICMP Code
    m_btIcmpCodesNot = createNotButton();
    m_btIcmpCodesNot->setObjectName("btIcmpCodesNot");
    m_icmpCodes = new IcmpSelector();
    m_icmpCodes->setObjectName("icmpCodes");

    connect(m_icmpCodes, &EditCombo::edited, this, &FilterEditDialog::updateTextByFields);

    // The codes are of the type selected
    connect(m_icmpTypes, &EditCombo::itemSelected, m_icmpCodes->lineEdit(), &LineEdit::clear);

    m_labelIcmpCodes = addWidgetsRow(layout, "ICMP Code:", { m_btIcmpCodesNot, m_icmpCodes });
}

QLayout *FilterEditDialog::setupActionsLayout()
{
    m_buttonGroupAction = new QButtonGroup(this);

    // By the button's id: FORT_RULE_FILTER_ACTION_*, 0 - the Rule's action
    m_rbRuleAction = createActionButton(/*actionTypeId=*/0, Qt::Key_R);
    m_rbRuleAction->setObjectName("rbRuleAction");
    m_rbRuleAction->setIcon(IconCache::icon(":/icons/script.png"));

    // Only a Rule's filter has it: a parentless widget shown is a window
    if (!isRuleFilter()) {
        m_rbRuleAction->hide();
    }

    m_rbAllow = createActionButton(FORT_RULE_FILTER_ACTION_ALLOW, Qt::Key_A);
    m_rbAllow->setObjectName("rbAllow");
    m_rbBlock = createActionButton(FORT_RULE_FILTER_ACTION_BLOCK, Qt::Key_B);
    m_rbBlock->setObjectName("rbBlock");
    m_rbAsk = createActionButton(FORT_RULE_FILTER_ACTION_ASK, Qt::Key_S);
    m_rbAsk->setObjectName("rbAsk");
    m_rbDrop = createActionButton(FORT_RULE_FILTER_ACTION_DROP, Qt::Key_D);
    m_rbDrop->setObjectName("rbDrop");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_rbRuleAction, m_rbAllow, m_rbBlock, m_rbAsk, m_rbDrop, /*stretch*/ nullptr });
    layout->setSpacing(12);

    return layout;
}

// The Alt+key shortcut checks the button
QRadioButton *FilterEditDialog::createActionButton(int actionTypeId, Qt::Key key)
{
    auto c = new QRadioButton();
    c->setIcon(IconCache::icon(ActionRange::actionTypeIconPath(actionTypeId)));
    c->setShortcut(QKeyCombination(Qt::ALT, key));

    m_buttonGroupAction->addButton(c, actionTypeId);

    connect(c, &QRadioButton::clicked, this, &FilterEditDialog::updateTextByFields);

    return c;
}

QCheckBox *FilterEditDialog::createFieldCheckBox()
{
    auto c = new QCheckBox();

    connect(c, &QCheckBox::clicked, this, &FilterEditDialog::updateTextByFields);

    return c;
}

QToolButton *FilterEditDialog::createNotButton()
{
    auto c = ControlUtil::createFlatToolButton(QString(), [&] { updateTextByFields(); });
    c->setCheckable(true);
    c->setText("=");

    connect(c, &QToolButton::toggled, c,
            [=](bool checked) { c->setText(checked ? QChar(0x2260) /* ≠ */ : QChar('=')); });

    return c;
}

// Replaces the edit's values with "=Local_IP" or "=Local_Port"
QToolButton *FilterEditDialog::createEqualButton(LineEdit *edit)
{
    auto c = ControlUtil::createIconToolButton(
            ":/icons/arrow_join.png", [&] { updateTextByFields(); });
    c->setCheckable(true);

    connect(c, &QToolButton::toggled, edit, &LineEdit::setDisabled);

    return c;
}

LineEdit *FilterEditDialog::createValuesEdit()
{
    auto c = new LineEdit();
    c->setClearButtonEnabled(true);

    connect(c, &LineEdit::textEdited, this, &FilterEditDialog::updateTextByFields);

    return c;
}

PlainTextEdit *FilterEditDialog::createValuesArea()
{
    auto c = new PlainTextEdit();

    connect(c, &PlainTextEdit::textChanged, this, &FilterEditDialog::updateTextByFields);

    return c;
}

// The nullptr widget is a stretch; the row's widgets are in a field widget, which can be hidden
QLabel *FilterEditDialog::addWidgetsRow(
        QFormLayout *layout, const QString &labelText, const QList<QWidget *> &widgets)
{
    auto rowLayout = ControlUtil::createHLayoutByWidgets(widgets, /*margin=*/0);
    rowLayout->setSpacing(4);

    auto field = ControlUtil::wrapToWidget(rowLayout);

    layout->addRow(labelText, field);

    return ControlUtil::formRowLabel(layout, field);
}

// The area is below the row's widgets, only it grows vertically
QLabel *FilterEditDialog::addAreaRow(QFormLayout *layout, const QString &labelText,
        const QList<QWidget *> &widgets, QWidget *area)
{
    auto rowLayout = ControlUtil::createVLayout();
    rowLayout->addLayout(ControlUtil::createHLayoutByWidgets(widgets, /*margin=*/0));
    rowLayout->addWidget(area);

    layout->addRow(labelText, rowLayout);

    return ControlUtil::formRowLabel(layout, rowLayout);
}

QLayout *FilterEditDialog::setupOptionsLayout()
{
    m_cbOptionLog = createFieldCheckBox();
    m_cbOptionLog->setObjectName("cbOptionLog");
    m_cbOptionLog->setIcon(IconCache::icon(":/icons/connect.png"));

    m_cbOptionNoLog = createFieldCheckBox();
    m_cbOptionNoLog->setObjectName("cbOptionNoLog");

    m_cbOptionAlert = createFieldCheckBox();
    m_cbOptionAlert->setObjectName("cbOptionAlert");
    m_cbOptionAlert->setIcon(IconCache::icon(":/icons/error.png"));

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_cbOptionLog, m_cbOptionNoLog, m_cbOptionAlert, /*stretch*/ nullptr }, /*margin=*/0);
    layout->setSpacing(4);

    return layout;
}

void FilterEditDialog::setupTextBox()
{
    // Text
    m_editText = new PlainTextEdit();
    m_editText->setObjectName("editText");
    m_editText->setReadOnly(true); // by the fields
    m_editText->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_editText->setFixedHeight(60); // 3 lines

    // Copy Text
    m_btCopyText = ControlUtil::createIconToolButton(
            ":/icons/page_copy.png", [&] { GuiUtil::setClipboardData(m_editText->toPlainText()); });
    m_btCopyText->setObjectName("btCopyText");

    // Paste Text
    m_btPasteText =
            ControlUtil::createIconToolButton(":/icons/page_paste.png", [&] { pasteText(); });
    m_btPasteText->setObjectName("btPasteText");

    auto buttonsLayout = ControlUtil::createVLayoutByWidgets(
            { m_btCopyText, m_btPasteText, /*stretch*/ nullptr }, /*margin=*/0);

    auto layout = ControlUtil::createHLayoutByWidgets({ m_editText });
    layout->addLayout(buttonsLayout);

    m_gbText = new QGroupBox();
    m_gbText->setLayout(layout);
}

QLayout *FilterEditDialog::setupButtons()
{
    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] {
        if (save()) {
            this->close();
        }
    });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Cancel
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");
    connect(m_btCancel, &QAbstractButton::clicked, this, &QWidget::close);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_btOk, 1, Qt::AlignRight);
    layout->addWidget(m_btCancel);

    return layout;
}

void FilterEditDialog::updateTextByFields()
{
    updateIcmpRows();

    m_editText->setText(filterText());

    updateClearButtons();
}

void FilterEditDialog::updateIcmpRows()
{
    const bool isIcmp = isIcmpProtocols();

    for (QLabel *label : { m_labelRemotePorts, m_labelLocalPorts }) {
        ControlUtil::setFormRowVisible(label, !isIcmp);
    }

    for (QLabel *label : { m_labelIcmpTypes, m_labelIcmpCodes }) {
        ControlUtil::setFormRowVisible(label, isIcmp);
    }

    m_separatorIcmp->setVisible(isIcmp);

    updateIcmpSelectors();
}

// The types' names by the checked protocols, the codes' ones by the type
void FilterEditDialog::updateIcmpSelectors()
{
    const bool isIcmp = m_cbProtocolIcmp->isChecked();
    const bool isIcmp6 = m_cbProtocolIcmp6->isChecked();

    m_icmpTypes->setTypes(isIcmp, isIcmp6);
    m_icmpCodes->setCodes(isIcmp, isIcmp6, m_icmpTypes->value());
}

void FilterEditDialog::updateClearButtons()
{
    ControlUtil::setVisibleAnimated(m_btHostsClear, !m_editHosts->toPlainText().isEmpty());
    ControlUtil::setVisibleAnimated(m_btRemoteIpsClear, !m_editRemoteIps->toPlainText().isEmpty());
}

QString FilterEditDialog::filterText() const
{
    FilterLineText line;

    line.addFilter(FORT_RULE_FILTER_TYPE_DIRECTION,
            checkedNames(directionCheckBoxes(), directionNames), m_btDirectionNot->isChecked());
    line.addFilter(FORT_RULE_FILTER_TYPE_PROTOCOL, protocolValues(), m_btProtocolsNot->isChecked());
    line.addFilter(FORT_RULE_FILTER_TYPE_AREA, checkedNames(areasCheckBoxes(), areaNames),
            m_btAreasNot->isChecked());
    addEditFilter(line, FORT_RULE_FILTER_TYPE_COUNTRY, m_btCountriesNot, m_editCountries);
    addAreaFilter(line, FORT_RULE_FILTER_TYPE_HOST, m_btHostsNot, m_editHosts);
    addAreaFilter(line, FORT_RULE_FILTER_TYPE_ADDRESS, m_btRemoteIpsNot, m_editRemoteIps);

    const bool isIcmp = isIcmpProtocols();

    if (!isIcmp) {
        addEditFilter(line, FORT_RULE_FILTER_TYPE_PORT, m_btRemotePortsNot, m_editRemotePorts);
    }

    addEditFilter(line, FORT_RULE_FILTER_TYPE_PATH, m_btPathsNot, m_editPaths);

    if (m_btLocalIpsEqual->isChecked()) {
        addEqualFilter(line, FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, m_btLocalIpsNot);
    } else {
        addEditFilter(line, FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, m_btLocalIpsNot, m_editLocalIps);
    }

    if (isIcmp) {
        addIcmpFilters(line);
    } else {
        addLocalPortFilter(line);
    }

    line.addFilter(FORT_RULE_FILTER_TYPE_OPTION, checkedNames(optionCheckBoxes(), optionNames));

    // The action is the last: the empty name of the Rule's action
    line.addFilter(FORT_RULE_FILTER_TYPE_ACTION,
            ActionRange::actionTypeName(quint8(m_buttonGroupAction->checkedId())));

    return line.text();
}

void FilterEditDialog::addLocalPortFilter(FilterLineText &line) const
{
    if (m_btLocalPortsEqual->isChecked()) {
        addEqualFilter(line, FORT_RULE_FILTER_TYPE_LOCAL_PORT, m_btLocalPortsNot);
    } else {
        addEditFilter(line, FORT_RULE_FILTER_TYPE_LOCAL_PORT, m_btLocalPortsNot, m_editLocalPorts);
    }
}

void FilterEditDialog::addIcmpFilters(FilterLineText &line) const
{
    addIcmpEditFilter(line, /*isCode=*/false, m_btIcmpTypesNot, m_icmpTypes->lineEdit());
    addIcmpEditFilter(line, /*isCode=*/true, m_btIcmpCodesNot, m_icmpCodes->lineEdit());
}

void FilterEditDialog::pasteText()
{
    const QString text = GuiUtil::getClipboardText();
    if (text.trimmed().isEmpty())
        return;

    if (!validateText(text) || !validateFields(text))
        return;

    setFilterLine(text.trimmed());

    // The text by the fields: with the kept action
    updateTextByFields();
}

void FilterEditDialog::setFilterLine(const FilterLineText &lineText)
{
    m_editText->setText(lineText.text());

    FilterLine line(lineText);
    line.parse();

    setActionFilter(line.filter(FORT_RULE_FILTER_TYPE_ACTION));

    setDirectionFilter(line.filter(FORT_RULE_FILTER_TYPE_DIRECTION));
    setProtocolFilter(line.filter(FORT_RULE_FILTER_TYPE_PROTOCOL));
    setAreasFilter(line.filter(FORT_RULE_FILTER_TYPE_AREA));
    setEditFilter(m_btCountriesNot, m_editCountries, line.filter(FORT_RULE_FILTER_TYPE_COUNTRY));
    setAreaFilter(m_btHostsNot, m_editHosts, line.filter(FORT_RULE_FILTER_TYPE_HOST));
    setAreaFilter(m_btRemoteIpsNot, m_editRemoteIps, line.filter(FORT_RULE_FILTER_TYPE_ADDRESS));

    // The ports' values are the ICMP's type and code in their fields
    const bool isIcmp = isIcmpProtocols();
    const RuleFilter *portFilter = line.filter(FORT_RULE_FILTER_TYPE_PORT);
    const RuleFilter *localPortFilter = line.filter(FORT_RULE_FILTER_TYPE_LOCAL_PORT);

    setEditFilter(m_btRemotePortsNot, m_editRemotePorts, isIcmp ? nullptr : portFilter);
    setEditFilter(m_btPathsNot, m_editPaths, line.filter(FORT_RULE_FILTER_TYPE_PATH));
    setEqualEditFilter(m_btLocalIpsNot, m_btLocalIpsEqual, m_editLocalIps,
            line.filter(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS));
    setEqualEditFilter(m_btLocalPortsNot, m_btLocalPortsEqual, m_editLocalPorts,
            isIcmp ? nullptr : localPortFilter);
    setEditFilter(m_btIcmpTypesNot, m_icmpTypes->lineEdit(), isIcmp ? localPortFilter : nullptr);
    setEditFilter(m_btIcmpCodesNot, m_icmpCodes->lineEdit(), isIcmp ? portFilter : nullptr);

    setOptionFilter(line.filter(FORT_RULE_FILTER_TYPE_OPTION));

    updateIcmpRows();
    updateClearButtons();
}

void FilterEditDialog::setActionFilter(const RuleFilter *filter)
{
    const quint8 actionTypeId =
            ActionRange::actionTypeIdByName(FilterLine::values(filter).value(0));

    // A Program's filter has no "By Rule" action: keep the current one
    if (actionTypeId == 0 && !isRuleFilter())
        return;

    QAbstractButton *button = m_buttonGroupAction->button(actionTypeId);
    if (button) {
        button->setChecked(true);
    }
}

QList<QCheckBox *> FilterEditDialog::directionCheckBoxes() const
{
    return { m_cbDirectionIn, m_cbDirectionOut };
}

void FilterEditDialog::setDirectionFilter(const RuleFilter *filter)
{
    m_btDirectionNot->setChecked(filterIsNot(filter));

    setCheckedNames(directionCheckBoxes(), directionNames, FilterLine::values(filter));
}

QList<QCheckBox *> FilterEditDialog::protocolCheckBoxes() const
{
    return { m_cbProtocolTcp, m_cbProtocolUdp, m_cbProtocolIcmp, m_cbProtocolIcmp6 };
}

// The check boxes' protocols and the edit's ones, e.g. "TCP, ICMP, 47"
QString FilterEditDialog::protocolValues() const
{
    QStringList values = { checkedNames(protocolCheckBoxes(), protocolNames),
        m_editProtocols->text().trimmed() };

    values.removeAll(QString());

    return values.join(", ");
}

void FilterEditDialog::setProtocolFilter(const RuleFilter *filter)
{
    m_btProtocolsNot->setChecked(filterIsNot(filter));

    const QStringList otherValues =
            setCheckedNames(protocolCheckBoxes(), protocolNames, FilterLine::values(filter));

    m_editProtocols->setStartText(otherValues.join(", "));
}

// Only ICMP or ICMPv6 is checked: their type's and code's fields are shown instead of the ports'
bool FilterEditDialog::isIcmpProtocols() const
{
    if (m_btProtocolsNot->isChecked())
        return false;

    if (!m_editProtocols->text().trimmed().isEmpty())
        return false;

    const bool isIcmp = m_cbProtocolIcmp->isChecked() || m_cbProtocolIcmp6->isChecked();
    const bool isPorts = m_cbProtocolTcp->isChecked() || m_cbProtocolUdp->isChecked();

    return isIcmp && !isPorts;
}

QList<QCheckBox *> FilterEditDialog::areasCheckBoxes() const
{
    return { m_cbAreaLocalhost, m_cbAreaLan, m_cbAreaInet };
}

void FilterEditDialog::setAreasFilter(const RuleFilter *filter)
{
    m_btAreasNot->setChecked(filterIsNot(filter));

    // By the main names, e.g. "Internet" for "INET"
    QStringList names;
    for (const QString &value : FilterLine::values(filter)) {
        names << AreaRange::areaName(AreaRange::areaIdByName(value));
    }

    setCheckedNames(areasCheckBoxes(), areaNames, names);
}

QList<QCheckBox *> FilterEditDialog::optionCheckBoxes() const
{
    return { m_cbOptionLog, m_cbOptionNoLog, m_cbOptionAlert };
}

void FilterEditDialog::setOptionFilter(const RuleFilter *filter)
{
    setCheckedNames(optionCheckBoxes(), optionNames, FilterLine::values(filter));
}

bool FilterEditDialog::save()
{
    if (!validateEditText())
        return false;

    emit filterSaved(m_editText->toPlainText().trimmed(), m_row);

    return true;
}

bool FilterEditDialog::validateEditText() const
{
    const QString text = m_editText->toPlainText();

    if (text.trimmed().isEmpty()) {
        m_editRemoteIps->setFocus();
        return false;
    }

    return validateText(text);
}

bool FilterEditDialog::validateText(const QString &text) const
{
    // The text as shown, not trimmed: for the error's place
    ConfBuffer confBuf;
    if (!confBuf.validateRuleText(text)) {
        showErrorMessage(confBuf.errorMessage());
        return false;
    }

    if (!isLineOfFilters(text.trimmed())) {
        showErrorMessage(tr("The text must be one line of filters"));
        return false;
    }

    return true;
}

// The pasted text is rebuilt by the fields: a filter without its field would be lost
bool FilterEditDialog::validateFields(const QString &text) const
{
    FilterLine line(text);
    line.parse();

    const RuleFilter *filter = findNoFieldFilter(line);
    if (!filter)
        return true;

    QString errorMessage = tr("No field for the filter: %1").arg(shortFilterText(*filter));

    const QString fieldsText = portFieldsText(line, *filter);
    if (!fieldsText.isEmpty()) {
        errorMessage += '\n' + tr("Use instead: %1").arg(fieldsText);
    }

    showErrorMessage(errorMessage);

    return false;
}
