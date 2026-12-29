#include "graphoptionsarea.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/controls/labelcolor.h>
#include <form/controls/labelspin.h>
#include <form/controls/labelspincombo.h>
#include <form/controls/selector/fontselector.h>
#include <form/graph/graph_types.h>
#include <form/graph/graphwindow.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <util/formatutil.h>
#include <util/iconcache.h>
#include <util/ini/inisetter.h>
#include <util/stringutil.h>

using namespace Fort;

namespace {

inline constexpr int speedFixedUnitPowerMax = 3; // Gb/s
inline constexpr int speedPrecisionMax = 3;

QLayout *createColumnLayout(const QList<QWidget *> &boxes)
{
    auto layout = ControlUtil::createVLayoutByWidgets(boxes);
    layout->setSpacing(10);
    layout->addStretch();

    return layout;
}

}

GraphOptionsArea::GraphOptionsArea(const IniGraph &iniGraph, QWidget *parent) :
    QWidget(parent), m_iniGraph(iniGraph)
{
    setupUi();
}

void GraphOptionsArea::resetToDefaults(const GraphDefaults &d)
{
    m_cbGraphHideOnClose->setChecked(d.hideOnClose);

    m_cbGraphAlwaysOnTop->setChecked(d.alwaysOnTop);
    m_cbGraphFrameless->setChecked(d.frameless);
    m_cbGraphClickThrough->setChecked(d.clickThrough);
    m_cbGraphHideOnHover->setChecked(d.hideOnHover);
    m_graphOpacity->spinBox()->setValue(d.opacity);
    m_graphHoverOpacity->spinBox()->setValue(d.hoverOpacity);
    m_graphBorderWidth->spinBox()->setValue(d.borderWidth);

    m_cbGraphShowInTaskbar->setChecked(d.showInTaskbar);
    m_graphTaskbarWidth->spinBox()->setValue(d.taskbarWidth);

    m_cbGraphShowGraph->setChecked(d.showGraph);
    ControlUtil::activateComboBox(m_comboGraphType, d.graphType);
    m_cbGraphShowTotal->setChecked(d.showTotal);
    m_cbGraphShowIn->setChecked(d.showIn);
    m_cbGraphShowOut->setChecked(d.showOut);
    m_graphBarWidth->spinBox()->setValue(d.barWidth);
    m_graphMaxSeconds->spinBox()->setValue(d.maxSeconds);
    m_graphFixedSpeed->spinBox()->setValue(d.fixedSpeed);
    m_cbGraphAnimation->setChecked(d.animation);
    resetGraphAxisLines(d.axisLines);
    m_cbGraphAxisTicks->setChecked(d.axisTicks);
    m_cbGraphGridLines->setChecked(d.gridLines);
    m_cbGraphYAxisLabels->setChecked(d.yAxisLabels);
    resetGraphFont(m_graphTickLabelFont, GraphFontTickLabel);

    m_cbGraphShowSpeed->setChecked(d.showSpeed);
    m_cbGraphShowFlag->setChecked(d.showFlag);
    resetGraphFont(m_graphSpeedLabelFont, GraphFontSpeedLabel);
    ControlUtil::activateComboBox(m_comboSpeedPosition, d.speedPosition);
    m_cbGraphSpeedInside->setChecked(d.speedInside);
    m_cbGraphSpeedSwapped->setChecked(d.speedSwapped);
    ControlUtil::activateComboBox(m_comboTrafUnit, d.trafUnit);
    ControlUtil::activateComboBox(m_comboSpeedFixedUnit, d.speedFixedUnit);
    ControlUtil::activateComboBox(m_comboSpeedPrecision, d.speedPrecision);

    ControlUtil::activateComboBox(m_comboTheme, d.theme);

    for (int i = 0; i < GraphColorCount; ++i) {
        const auto type = GraphColorType(i);

        m_graphColors[i]->setColor(d.colors[type][/*dark=*/false]);
        m_graphColors[i]->setDarkColor(d.colors[type][/*dark=*/true]);
    }
}

void GraphOptionsArea::retranslateUi()
{
    m_gbWindow->setTitle(tr("Window"));
    m_gbGeometry->setTitle(tr("Window Geometry"));
    m_gbTaskbar->setTitle(tr("Taskbar"));
    m_gbGraph->setTitle(tr("Graph"));
    m_gbSpeed->setTitle(tr("Speed"));
    m_gbColors->setTitle(tr("Colors (Light | Dark)"));

    m_cbGraphHideOnClose->setText(tr("Hide on close"));

    m_cbGraphAlwaysOnTop->setText(tr("Always on top"));
    m_cbGraphFrameless->setText(tr("Frameless"));
    m_cbGraphClickThrough->setText(tr("Click through"));
    m_cbGraphHideOnHover->setText(tr("Hide on hover"));
    m_graphOpacity->label()->setText(tr("Opacity:"));
    m_graphHoverOpacity->label()->setText(tr("Hover opacity:"));
    m_graphBorderWidth->label()->setText(tr("Border width:"));

    m_cbGraphMaximized->setText(tr("Maximized"));
    m_graphX->label()->setText(tr("X:"));
    m_graphY->label()->setText(tr("Y:"));
    m_graphWidth->label()->setText(tr("Width:"));
    m_graphHeight->label()->setText(tr("Height:"));

    m_cbGraphShowInTaskbar->setText(tr("Show in taskbar"));
    m_graphTaskbarWidth->label()->setText(tr("Width:"));

    m_cbGraphShowGraph->setText(tr("Show graph"));
    m_labelGraphType->setText(tr("Graph type:"));
    retranslateGraphTypeCombo();
    m_labelGraphShow->setText(tr("Show:"));
    m_cbGraphShowTotal->setText(tr("Total"));
    m_cbGraphShowIn->setText(tr("Download"));
    m_cbGraphShowOut->setText(tr("Upload"));
    m_graphBarWidth->label()->setText(tr("Bar width:"));
    m_graphMaxSeconds->label()->setText(tr("History length:"));
    m_graphMaxSeconds->setToolTip(tr("How many seconds of the traffic the graph shows"));
    m_graphFixedSpeed->label()->setText(tr("Fixed speed:"));
    m_graphFixedSpeed->setToolTip(
            tr("The constant top of the speed scale instead of the automatic one"));
    retranslateFixedSpeedCombo();
    m_cbGraphAnimation->setText(tr("Animation"));
    m_labelGraphAxisLines->setText(tr("Axis lines:"));
    retranslateGraphAxisLines();
    m_cbGraphAxisTicks->setText(tr("Axis ticks"));
    m_cbGraphGridLines->setText(tr("Grid lines"));
    m_cbGraphYAxisLabels->setText(tr("Y axis scale labels"));
    m_labelTickLabelFont->setText(tr("Tick label font:"));
    m_graphTickLabelFont->retranslateUi();

    m_cbGraphShowSpeed->setText(tr("Show speed"));
    m_cbGraphShowFlag->setText(tr("Show my country's flag"));
    m_cbGraphShowFlag->setToolTip(
            tr("Request the public IP address's country from ip-api.com by unencrypted HTTP,\n"
               "while the graph is shown, by the \"My IP check interval\" of the Options.\n\n"
               "The address and its city are shown in the graph's popup."));
    m_labelSpeedLabelFont->setText(tr("Speed label font:"));
    m_graphSpeedLabelFont->retranslateUi();
    m_labelSpeedPosition->setText(tr("Position:"));
    retranslateSpeedPositionCombo();
    m_cbGraphSpeedInside->setText(tr("Inside the graph"));
    m_cbGraphSpeedSwapped->setText(tr("Swap order"));
    m_cbGraphSpeedSwapped->setToolTip(tr("Show the upload speed before the download one"));
    m_labelTrafUnits->setText(tr("Units:"));
    m_labelSpeedFixedUnit->setText(tr("Fixed unit:"));
    retranslateSpeedFixedUnitCombo();
    m_labelSpeedPrecision->setText(tr("Precision:"));
    m_labelSpeedPrecision->setToolTip(tr("Digits after the decimal point"));
    retranslateSpeedPrecisionCombo();

    m_labelTheme->setText(tr("Theme:"));
    retranslateThemeCombo();
    retranslateGraphColors();
}

void GraphOptionsArea::retranslateFixedSpeedCombo()
{
    auto names = m_graphFixedSpeed->names();

    names.replace(0, tr("Custom"));
    names.replace(1, tr("Auto-scale"));

    m_graphFixedSpeed->setNames(names);
}

void GraphOptionsArea::retranslateGraphAxisLines()
{
    const QStringList names = GraphTypes::sideNames();

    for (int i = 0; i < GraphSideCount; ++i) {
        m_cbGraphAxisLines[i]->setText(names[i]);
    }
}

void GraphOptionsArea::retranslateGraphColors()
{
    // Sync with GraphColorType
    const QStringList names = { tr("Background:"), tr("Border:"), tr("Download:"), tr("Upload:"),
        tr("Total:"), tr("Axis:"), tr("Tick label:"), tr("Speed label:"), tr("Grid:") };

    for (int i = 0; i < GraphColorCount; ++i) {
        m_graphColors[i]->label()->setText(names[i]);
    }
}

void GraphOptionsArea::retranslateGraphTypeCombo()
{
    ControlUtil::setComboBoxTexts(
            m_comboGraphType, GraphTypes::graphTypeNames(), iniGraph().graphType());
}

void GraphOptionsArea::retranslateSpeedFixedUnitCombo()
{
    const auto unitFormat = FormatUtil::graphUnitFormat(iniGraph().trafUnit());

    QStringList names = { tr("Adaptive") };
    for (int power = 0; power <= speedFixedUnitPowerMax; ++power) {
        names.append(FormatUtil::formatSpeedUnit(power, unitFormat));
    }

    ControlUtil::setComboBoxTexts(m_comboSpeedFixedUnit, names, iniGraph().speedFixedUnit());
}

void GraphOptionsArea::retranslateSpeedPositionCombo()
{
    ControlUtil::setComboBoxTexts(
            m_comboSpeedPosition, GraphTypes::sideNames(), iniGraph().speedPosition());
}

void GraphOptionsArea::retranslateSpeedPrecisionCombo()
{
    QStringList names = { tr("Auto") };
    for (int precision = 0; precision <= speedPrecisionMax; ++precision) {
        names.append(QLocale().toString(0.0, 'f', precision));
    }

    ControlUtil::setComboBoxTexts(m_comboSpeedPrecision, names, iniGraph().speedPrecision());
}

void GraphOptionsArea::retranslateThemeCombo()
{
    ControlUtil::setComboBoxTexts(m_comboTheme, GraphTypes::themeNames(), iniGraph().theme());
}

template<typename T>
std::function<void(T)> GraphOptionsArea::iniGraphSetter(
        T (IniGraph::*iniValue)() const, void (IniGraph::*setIniValue)(T))
{
    return iniSetter([this]() -> IniGraph & { return iniGraph(); }, iniValue, setIniValue,
            [this] { emit edited(); });
}

QCheckBox *GraphOptionsArea::createIniGraphCheckBox(
        bool (IniGraph::*iniFlag)() const, void (IniGraph::*setIniFlag)(bool))
{
    return ControlUtil::createCheckBox(
            (iniGraph().*iniFlag)(), iniGraphSetter(iniFlag, setIniFlag));
}

QComboBox *GraphOptionsArea::createIniGraphComboBox(const QStringList &texts,
        int (IniGraph::*iniValue)() const, void (IniGraph::*setIniValue)(int))
{
    auto c = ControlUtil::createComboBox(texts, iniGraphSetter(iniValue, setIniValue));
    c->setFixedWidth(110);
    c->setCurrentIndex((iniGraph().*iniValue)());

    return c;
}

void GraphOptionsArea::setupUi()
{
    auto layout = setupColumns();
    layout->setContentsMargins(0, 0, 0, 0);

    this->setLayout(layout);
}

QLayout *GraphOptionsArea::setupColumns()
{
    // Column #1
    auto colLayout1 = setupColumn1();

    // Column #2
    auto colLayout2 = setupColumn2();

    // Column #3
    auto colLayout3 = setupColumn3();

    // Main layout
    auto layout = new QHBoxLayout();
    layout->addLayout(colLayout1);
    layout->addStretch();
    layout->addLayout(colLayout2);
    layout->addStretch();
    layout->addLayout(colLayout3);
    layout->addStretch();

    return layout;
}

QLayout *GraphOptionsArea::setupColumn1()
{
    // Window Group Box
    setupWindowBox();

    // Window Geometry Group Box
    setupGeometryBox();

    // Taskbar Group Box
    setupTaskbarBox();

    return createColumnLayout({ m_gbWindow, m_gbGeometry, m_gbTaskbar });
}

QLayout *GraphOptionsArea::setupColumn2()
{
    // Graph Group Box
    setupGraphBox();

    // Speed Group Box
    setupSpeedBox();

    return createColumnLayout({ m_gbGraph, m_gbSpeed });
}

QLayout *GraphOptionsArea::setupColumn3()
{
    // Graph Colors Group Box
    setupColorsBox();

    return createColumnLayout({ m_gbColors });
}

void GraphOptionsArea::setupWindowBox()
{
    setupWindowCheckboxes();
    setupWindowOpacity();
    setupWindowBorder();

    auto layout = ControlUtil::createVLayoutByWidgets({
            m_cbGraphHideOnClose,
            ControlUtil::createSeparator(),
            m_cbGraphAlwaysOnTop,
            m_cbGraphFrameless,
            m_cbGraphClickThrough,
            m_cbGraphHideOnHover,
            ControlUtil::createSeparator(),
            m_graphOpacity,
            m_graphHoverOpacity,
            m_graphBorderWidth,
    });

    m_gbWindow = new QGroupBox();
    m_gbWindow->setLayout(layout);
}

void GraphOptionsArea::setupWindowCheckboxes()
{
    m_cbGraphHideOnClose =
            createIniGraphCheckBox(&IniGraph::hideOnClose, &IniGraph::setHideOnClose);
    m_cbGraphHideOnClose->setObjectName("cbGraphHideOnClose");
    m_cbGraphAlwaysOnTop =
            createIniGraphCheckBox(&IniGraph::alwaysOnTop, &IniGraph::setAlwaysOnTop);
    m_cbGraphAlwaysOnTop->setObjectName("cbGraphAlwaysOnTop");
    m_cbGraphFrameless = createIniGraphCheckBox(&IniGraph::frameless, &IniGraph::setFrameless);
    m_cbGraphFrameless->setObjectName("cbGraphFrameless");
    m_cbGraphClickThrough =
            createIniGraphCheckBox(&IniGraph::clickThrough, &IniGraph::setClickThrough);
    m_cbGraphClickThrough->setObjectName("cbGraphClickThrough");
    m_cbGraphHideOnHover =
            createIniGraphCheckBox(&IniGraph::hideOnHover, &IniGraph::setHideOnHover);
    m_cbGraphHideOnHover->setObjectName("cbGraphHideOnHover");
}

void GraphOptionsArea::setupWindowOpacity()
{
    m_graphOpacity = ControlUtil::createSpin({ iniGraph().opacity(), 0, 100 }, " %",
            iniGraphSetter(&IniGraph::opacity, &IniGraph::setOpacity));
    m_graphOpacity->setObjectName("graphOpacity");

    m_graphHoverOpacity = ControlUtil::createSpin({ iniGraph().hoverOpacity(), 0, 100 }, " %",
            iniGraphSetter(&IniGraph::hoverOpacity, &IniGraph::setHoverOpacity));
    m_graphHoverOpacity->setObjectName("graphHoverOpacity");
}

void GraphOptionsArea::setupWindowBorder()
{
    m_graphBorderWidth = ControlUtil::createSpin({ iniGraph().borderWidth(), 0, 99 }, " px",
            iniGraphSetter(&IniGraph::borderWidth, &IniGraph::setBorderWidth));
    m_graphBorderWidth->setObjectName("graphBorderWidth");
}

void GraphOptionsArea::setupGeometryBox()
{
    saveGraphWindowGeometry();

    setupGeometryControls();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_cbGraphMaximized, m_graphX, m_graphY, m_graphWidth, m_graphHeight });

    m_gbGeometry = new QGroupBox();
    m_gbGeometry->setLayout(layout);
}

void GraphOptionsArea::saveGraphWindowGeometry()
{
    // The window saves its geometry on close only
    const auto w = windowManager()->graphWindow(iniGraph().graphId());
    if (w) {
        w->saveWindowGeometry();
    }
}

void GraphOptionsArea::setupGeometryControls()
{
    m_cbGraphMaximized = createIniGraphCheckBox(&IniGraph::maximized, &IniGraph::setMaximized);
    m_cbGraphMaximized->setObjectName("cbGraphMaximized");

    const QRect rect = iniGraph().geometry();

    m_graphX = createGeometrySpin(rect.x(), -99999);
    m_graphX->setObjectName("graphX");
    m_graphY = createGeometrySpin(rect.y(), -99999);
    m_graphY->setObjectName("graphY");
    m_graphWidth = createGeometrySpin(rect.width(), 0);
    m_graphWidth->setObjectName("graphWidth");
    m_graphHeight = createGeometrySpin(rect.height(), 0);
    m_graphHeight->setObjectName("graphHeight");
}

LabelSpin *GraphOptionsArea::createGeometrySpin(int value, int min)
{
    return ControlUtil::createSpin(
            { value, min, 99999 }, " px", [&](int /*v*/) { onGeometryEdited(); });
}

void GraphOptionsArea::onGeometryEdited()
{
    const QRect rect(m_graphX->spinBox()->value(), m_graphY->spinBox()->value(),
            m_graphWidth->spinBox()->value(), m_graphHeight->spinBox()->value());

    if (iniGraph().geometry() != rect) {
        iniGraph().setGeometry(rect);
        emit edited();
    }
}

void GraphOptionsArea::setupTaskbarBox()
{
    m_cbGraphShowInTaskbar =
            createIniGraphCheckBox(&IniGraph::showInTaskbar, &IniGraph::setShowInTaskbar);
    m_cbGraphShowInTaskbar->setObjectName("cbGraphShowInTaskbar");

    m_graphTaskbarWidth = ControlUtil::createSpin({ iniGraph().taskbarWidth(), 1, 9999 }, " px",
            iniGraphSetter(&IniGraph::taskbarWidth, &IniGraph::setTaskbarWidth));
    m_graphTaskbarWidth->setObjectName("graphTaskbarWidth");

    auto layout =
            ControlUtil::createVLayoutByWidgets({ m_cbGraphShowInTaskbar, m_graphTaskbarWidth });

    m_gbTaskbar = new QGroupBox();
    m_gbTaskbar->setLayout(layout);
}

void GraphOptionsArea::setupGraphBox()
{
    m_cbGraphShowGraph = createIniGraphCheckBox(&IniGraph::showGraph, &IniGraph::setShowGraph);
    m_cbGraphShowGraph->setObjectName("cbGraphShowGraph");

    // Graph Type
    auto graphTypeLayout = setupGraphTypeLayout();

    // Graphs to Show
    auto graphShowLayout = setupGraphShowLayout();

    setupGraphOptions();
    setupGraphViewOptions();

    auto layout = ControlUtil::createVLayoutByWidgets({ m_cbGraphShowGraph });
    layout->addLayout(graphTypeLayout);
    layout->addLayout(graphShowLayout);

    ControlUtil::fillLayoutByWidgets(layout,
            { ControlUtil::createSeparator(), m_graphBarWidth, m_graphMaxSeconds, m_graphFixedSpeed,
                    ControlUtil::createSeparator(), m_cbGraphAnimation });
    layout->addLayout(setupGraphAxisLinesLayout());
    ControlUtil::fillLayoutByWidgets(
            layout, { m_cbGraphAxisTicks, m_cbGraphGridLines, m_cbGraphYAxisLabels });
    layout->addLayout(ControlUtil::createRowLayout(
            m_labelTickLabelFont, m_graphTickLabelFont, /*stretch1=*/0));

    m_gbGraph = new QGroupBox();
    m_gbGraph->setLayout(layout);
}

QLayout *GraphOptionsArea::setupGraphTypeLayout()
{
    m_labelGraphType = ControlUtil::createLabel();

    m_comboGraphType = createIniGraphComboBox({}, &IniGraph::graphType, &IniGraph::setGraphType);
    m_comboGraphType->setObjectName("comboGraphType");

    return ControlUtil::createRowLayout(m_labelGraphType, m_comboGraphType);
}

QLayout *GraphOptionsArea::setupGraphShowLayout()
{
    m_labelGraphShow = ControlUtil::createLabel();

    setupGraphShowCheckboxes();

    return ControlUtil::createHLayoutByWidgets(
            { m_labelGraphShow, /*stretch*/ nullptr, m_cbGraphShowTotal, m_cbGraphShowIn,
                    m_cbGraphShowOut },
            /*margin=*/0);
}

void GraphOptionsArea::setupGraphShowCheckboxes()
{
    m_cbGraphShowTotal = createIniGraphCheckBox(&IniGraph::showTotal, &IniGraph::setShowTotal);
    m_cbGraphShowTotal->setObjectName("cbGraphShowTotal");
    m_cbGraphShowIn = createIniGraphCheckBox(&IniGraph::showIn, &IniGraph::setShowIn);
    m_cbGraphShowIn->setObjectName("cbGraphShowIn");
    m_cbGraphShowOut = createIniGraphCheckBox(&IniGraph::showOut, &IniGraph::setShowOut);
    m_cbGraphShowOut->setObjectName("cbGraphShowOut");
}

void GraphOptionsArea::setupGraphOptions()
{
    m_graphBarWidth = ControlUtil::createSpin({ iniGraph().barWidth(), 1, 99 }, " px",
            iniGraphSetter(&IniGraph::barWidth, &IniGraph::setBarWidth));
    m_graphBarWidth->setObjectName("graphBarWidth");

    m_graphMaxSeconds = ControlUtil::createSpin({ iniGraph().maxSeconds(), 0, 9999 }, {},
            iniGraphSetter(&IniGraph::maxSeconds, &IniGraph::setMaxSeconds));
    m_graphMaxSeconds->setObjectName("graphMaxSeconds");

    setupGraphFixedSpeed();
}

void GraphOptionsArea::setupGraphFixedSpeed()
{
    const std::array speedValues = { 100, 0, 500, 1024, 3 * 1024, 5 * 1024, 10 * 1024, 20 * 1024,
        50 * 1024 };

    QStringList speedNames;
    for (const int kbits : speedValues) {
        const auto name = FormatUtil::formatSpeed(kbits * 1024LL);
        speedNames.append(name);
    }

    const auto speedValuesList = SpinCombo::makeValuesList(speedValues);
    m_graphFixedSpeed =
            ControlUtil::createSpinCombo({ iniGraph().fixedSpeed(), 0, 9999999 }, speedValuesList,
                    " Kb/s", iniGraphSetter(&IniGraph::fixedSpeed, &IniGraph::setFixedSpeed));
    m_graphFixedSpeed->setObjectName("graphFixedSpeed");
    m_graphFixedSpeed->setNames(speedNames);
}

void GraphOptionsArea::setupGraphViewOptions()
{
    m_cbGraphAnimation = createIniGraphCheckBox(&IniGraph::animation, &IniGraph::setAnimation);
    m_cbGraphAnimation->setObjectName("cbGraphAnimation");
    m_cbGraphAxisTicks = createIniGraphCheckBox(&IniGraph::axisTicks, &IniGraph::setAxisTicks);
    m_cbGraphAxisTicks->setObjectName("cbGraphAxisTicks");
    m_cbGraphGridLines = createIniGraphCheckBox(&IniGraph::gridLines, &IniGraph::setGridLines);
    m_cbGraphGridLines->setObjectName("cbGraphGridLines");
    m_cbGraphYAxisLabels =
            createIniGraphCheckBox(&IniGraph::yAxisLabels, &IniGraph::setYAxisLabels);
    m_cbGraphYAxisLabels->setObjectName("cbGraphYAxisLabels");

    m_labelTickLabelFont = ControlUtil::createLabel();

    m_graphTickLabelFont = createGraphFont(GraphFontTickLabel);
    m_graphTickLabelFont->setObjectName("graphTickLabelFont");
}

QLayout *GraphOptionsArea::setupGraphAxisLinesLayout()
{
    m_labelGraphAxisLines = ControlUtil::createLabel();

    QList<QWidget *> widgets = { m_labelGraphAxisLines, /*stretch*/ nullptr };

    for (int i = 0; i < GraphSideCount; ++i) {
        auto c = createGraphAxisLine(GraphSide(i));
        m_cbGraphAxisLines[i] = c;
        widgets.append(c);
    }

    return ControlUtil::createHLayoutByWidgets(widgets, /*margin=*/0);
}

QCheckBox *GraphOptionsArea::createGraphAxisLine(GraphSide side)
{
    const bool checked = (iniGraph().axisLines() & GraphTypes::axisLineMask(side)) != 0;

    auto c = ControlUtil::createCheckBox(
            checked, [=, this](bool checked) { setGraphAxisLine(side, checked); });
    c->setObjectName(QString("cbGraphAxisLine%1").arg(int(side)));

    return c;
}

void GraphOptionsArea::resetGraphAxisLines(int lines)
{
    for (int i = 0; i < GraphSideCount; ++i) {
        const int mask = GraphTypes::axisLineMask(GraphSide(i));
        m_cbGraphAxisLines[i]->setChecked((lines & mask) != 0);
    }
}

void GraphOptionsArea::setGraphAxisLine(GraphSide side, bool on)
{
    const int mask = GraphTypes::axisLineMask(side);
    const int lines = iniGraph().axisLines();
    const int v = on ? (lines | mask) : (lines & ~mask);

    if (v == lines)
        return;

    iniGraph().setAxisLines(v);
    emit edited();
}

FontSelector *GraphOptionsArea::createGraphFont(GraphFontType type)
{
    const QFont baseFont = WindowManager::defaultFont();

    auto c = new FontSelector();
    c->setDefaultFont(IniGraph::fontDefault(type, baseFont));
    c->setSelectedFont(iniGraph().font(type, baseFont));

    connect(c, &FontSelector::fontSelected, this,
            [=, this](const QFont &font) { setGraphFont(type, font); });

    return c;
}

void GraphOptionsArea::resetGraphFont(FontSelector *c, GraphFontType type)
{
    const QFont font = c->defaultFont();

    c->setSelectedFont(font);
    setGraphFont(type, font);
}

void GraphOptionsArea::setGraphFont(GraphFontType type, const QFont &v)
{
    const QFont baseFont = WindowManager::defaultFont();

    if (iniGraph().font(type, baseFont) == v)
        return;

    iniGraph().setFont(type, v, baseFont);
    emit edited();
}

void GraphOptionsArea::setupSpeedBox()
{
    m_cbGraphShowSpeed = createIniGraphCheckBox(&IniGraph::showSpeed, &IniGraph::setShowSpeed);
    m_cbGraphShowSpeed->setObjectName("cbGraphShowSpeed");

    m_cbGraphShowFlag = createIniGraphCheckBox(&IniGraph::showFlag, &IniGraph::setShowFlag);
    m_cbGraphShowFlag->setObjectName("cbGraphShowFlag");

    m_labelSpeedLabelFont = ControlUtil::createLabel();

    m_graphSpeedLabelFont = createGraphFont(GraphFontSpeedLabel);
    m_graphSpeedLabelFont->setObjectName("graphSpeedLabelFont");

    // Position
    auto speedPositionLayout = setupSpeedPositionLayout();

    m_cbGraphSpeedInside =
            createIniGraphCheckBox(&IniGraph::speedInside, &IniGraph::setSpeedInside);
    m_cbGraphSpeedInside->setObjectName("cbGraphSpeedInside");

    m_cbGraphSpeedSwapped =
            createIniGraphCheckBox(&IniGraph::speedSwapped, &IniGraph::setSpeedSwapped);
    m_cbGraphSpeedSwapped->setObjectName("cbGraphSpeedSwapped");

    // Traffic Units
    auto trafUnitsLayout = setupTrafUnitsLayout();

    // Fixed Unit
    auto speedFixedUnitLayout = setupSpeedFixedUnitLayout();

    // Precision
    auto speedPrecisionLayout = setupSpeedPrecisionLayout();

    auto layout = ControlUtil::createVLayoutByWidgets({ m_cbGraphShowSpeed, m_cbGraphShowFlag });
    layout->addLayout(ControlUtil::createRowLayout(
            m_labelSpeedLabelFont, m_graphSpeedLabelFont, /*stretch1=*/0));
    layout->addLayout(speedPositionLayout);
    layout->addWidget(m_cbGraphSpeedInside);
    layout->addWidget(m_cbGraphSpeedSwapped);
    layout->addLayout(trafUnitsLayout);
    layout->addLayout(speedFixedUnitLayout);
    layout->addLayout(speedPrecisionLayout);

    m_gbSpeed = new QGroupBox();
    m_gbSpeed->setLayout(layout);
}

QLayout *GraphOptionsArea::setupSpeedPositionLayout()
{
    m_labelSpeedPosition = ControlUtil::createLabel();

    m_comboSpeedPosition =
            createIniGraphComboBox({}, &IniGraph::speedPosition, &IniGraph::setSpeedPosition);
    m_comboSpeedPosition->setObjectName("comboSpeedPosition");

    return ControlUtil::createRowLayout(m_labelSpeedPosition, m_comboSpeedPosition);
}

QLayout *GraphOptionsArea::setupTrafUnitsLayout()
{
    m_labelTrafUnits = ControlUtil::createLabel();

    m_comboTrafUnit = createIniGraphComboBox(
            FormatUtil::graphUnitNames(), &IniGraph::trafUnit, &IniGraph::setTrafUnit);
    m_comboTrafUnit->setObjectName("comboTrafUnit");

    // The fixed units' names are of the units' format
    connect(m_comboTrafUnit, QOverload<int>::of(&QComboBox::activated), this,
            &GraphOptionsArea::retranslateSpeedFixedUnitCombo);

    return ControlUtil::createRowLayout(m_labelTrafUnits, m_comboTrafUnit);
}

QLayout *GraphOptionsArea::setupSpeedFixedUnitLayout()
{
    m_labelSpeedFixedUnit = ControlUtil::createLabel();

    m_comboSpeedFixedUnit =
            createIniGraphComboBox({}, &IniGraph::speedFixedUnit, &IniGraph::setSpeedFixedUnit);
    m_comboSpeedFixedUnit->setObjectName("comboSpeedFixedUnit");

    return ControlUtil::createRowLayout(m_labelSpeedFixedUnit, m_comboSpeedFixedUnit);
}

QLayout *GraphOptionsArea::setupSpeedPrecisionLayout()
{
    m_labelSpeedPrecision = ControlUtil::createLabel();

    m_comboSpeedPrecision =
            createIniGraphComboBox({}, &IniGraph::speedPrecision, &IniGraph::setSpeedPrecision);
    m_comboSpeedPrecision->setObjectName("comboSpeedPrecision");

    return ControlUtil::createRowLayout(m_labelSpeedPrecision, m_comboSpeedPrecision);
}

void GraphOptionsArea::setupColorsBox()
{
    // Theme
    auto themeLayout = setupThemeLayout();

    setupGraphColors();

    auto layout = new QVBoxLayout();
    layout->addLayout(themeLayout);
    layout->addWidget(ControlUtil::createSeparator());

    ControlUtil::fillLayoutByWidgets(
            layout, QList<QWidget *>(m_graphColors.begin(), m_graphColors.end()));

    m_gbColors = new QGroupBox();
    m_gbColors->setLayout(layout);
}

QLayout *GraphOptionsArea::setupThemeLayout()
{
    m_labelTheme = ControlUtil::createLabel();

    m_comboTheme = createIniGraphComboBox({}, &IniGraph::theme, &IniGraph::setTheme);
    m_comboTheme->setObjectName("comboTheme");

    return ControlUtil::createRowLayout(m_labelTheme, m_comboTheme);
}

void GraphOptionsArea::setupGraphColors()
{
    for (int i = 0; i < GraphColorCount; ++i) {
        m_graphColors[i] = createGraphColor(GraphColorType(i));
    }
}

LabelColor *GraphOptionsArea::createGraphColor(GraphColorType type)
{
    auto c = ControlUtil::createLabelColor(
            iniGraph().color(type, /*dark=*/false), iniGraph().color(type, /*dark=*/true),
            [=, this](const QColor &v) { setGraphColor(type, /*dark=*/false, v); },
            [=, this](const QColor &v) { setGraphColor(type, /*dark=*/true, v); });

    const QString key = IniGraph::colorKey(type, /*dark=*/false);
    c->setObjectName("graph" + StringUtil::capitalize(key));

    return c;
}

void GraphOptionsArea::setGraphColor(GraphColorType type, bool dark, const QColor &v)
{
    if (iniGraph().color(type, dark) == v)
        return;

    iniGraph().setColor(type, dark, v);
    emit edited();
}
