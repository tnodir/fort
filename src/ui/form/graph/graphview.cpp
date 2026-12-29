#include "graphview.h"

#include <QApplication>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QStyleHints>

#include <common/fortcountry.h>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <manager/nativeeventfilter.h>
#include <manager/windowmanager.h>
#include <stat/statmanager.h>
#include <user/iniuser.h>
#include <util/dateutil.h>
#include <util/guiutil.h>
#include <util/net/countryrange.h>
#include <util/net/myipfetcher.h>
#include <util/osutil.h>

using namespace Fort;

namespace {

bool isDarkSystemTheme(const IniGraph &ini)
{
    // The taskbar follows the system's theme, not the apps' one
    if (ini.showInTaskbar()) {
        return !OsUtil::isSystemLightTheme();
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    return QApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
#endif
}

bool isDarkTheme(const IniGraph &ini)
{
    switch (GraphTypes::themeByIndex(ini.theme())) {
    case GraphThemeLight:
        return false;
    case GraphThemeDark:
        return true;
    default:
        return isDarkSystemTheme(ini);
    }
}

}

GraphView::GraphView(int graphId, QWidget *parent) :
    QWidget(parent), m_iniGraph(Fort::iniUser(), graphId)
{
    setupUi();
    setupOptions();
    setupTimer();

    connect(statManager(), &StatManager::trafficAdded, this, &GraphView::addTraffic);
}

void GraphView::setupUi()
{
    m_plot = new GraphPlot();

    connect(m_plot, &GraphPlot::resized, this, &GraphView::updateGraph);

    connect(m_plot, &GraphPlot::mouseRightClick, this, [&](QMouseEvent *event) {
        windowManager()->trayIcon()->menu()->popupAt(GuiUtil::globalPos(event));
    });

    auto layout = ControlUtil::createVLayoutByWidgets({ m_plot }, /*margin=*/0);
    setLayout(layout);
}

void GraphView::setupOptions()
{
    forceUpdateOptions();

    connect(confManager(), &ConfManager::iniUserChanged, this, &GraphView::updateOptions);

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    connect(QApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            &GraphView::forceUpdateOptions);
#endif

    connect(nativeEventFilter(), &NativeEventFilter::themeChanged, this, [&] {
        if (iniGraph().showInTaskbar()) {
            forceUpdateOptions();
        }
    });
}

void GraphView::forceUpdateOptions()
{
    updateOptions();
}

void GraphView::updateOptions(bool onlyFlags)
{
    if (onlyFlags)
        return;

    const IniGraph &ini = iniGraph();

    updateColors(ini);
    updateFonts(ini);
    updateFormat(ini);
    updateSpeedLayout(ini);

    updateGraph();

    emit optionsUpdated();
}

void GraphView::updateColors(const IniGraph &ini)
{
    m_plot->setColors(getColors(ini));
}

void GraphView::updateFonts(const IniGraph &ini)
{
    const QFont baseFont = m_plot->font();

    m_plot->setTickLabelFont(ini.font(GraphFontTickLabel, baseFont));
    m_plot->setSpeedLabelFont(ini.font(GraphFontSpeedLabel, baseFont));
}

void GraphView::updateFormat(const IniGraph &ini)
{
    m_plot->setGraphVisible(ini.showGraph());
    m_plot->setMaxSeconds(ini.maxSeconds());
    m_plot->setGraphType(GraphTypes::graphTypeByIndex(ini.graphType()));
    m_plot->setTotalVisible(ini.showTotal());
    m_plot->setInVisible(ini.showIn());
    m_plot->setOutVisible(ini.showOut());
    m_plot->setBarWidth(ini.barWidth());
    m_plot->setBorderWidth(ini.borderWidth());
    m_plot->setAxisLines(ini.axisLines());
    m_plot->setAxisTicksVisible(ini.axisTicks());
    m_plot->setGridVisible(ini.gridLines());
    m_plot->setYAxisLabelsVisible(ini.yAxisLabels());
    m_plot->setUnitFormat(FormatUtil::graphUnitFormat(ini.trafUnit()));
    m_plot->setSpeedPower(ini.speedFixedUnit() - 1);
    m_plot->setSpeedPrecision(ini.speedPrecision() - 1);
    m_plot->setFixedValueMax(ini.fixedSpeed() * 1024LL);
    m_plot->setAnimated(ini.animation());
}

void GraphView::updateSpeedLayout(const IniGraph &ini)
{
    m_plot->setSpeedVisible(ini.showSpeed());
    m_plot->setSpeedPosition(GraphTypes::speedPositionByIndex(ini.speedPosition()));
    m_plot->setSpeedInside(ini.speedInside());
    m_plot->setSpeedSwapped(ini.speedSwapped());
    m_plot->setFlagVisible(ini.showFlag());
}

void GraphView::setupTimer()
{
    connect(&m_updateTimer, &QTimer::timeout, this, &GraphView::updateGraph);

    m_updateTimer.startSeconds();
}

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
void GraphView::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);

    // The theme is told by the palette
    if (event->type() == QEvent::PaletteChange) {
        forceUpdateOptions();
    }
}
#endif

void GraphView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);

    updateGraph(); // the hidden view isn't updated
}

void GraphView::addTraffic(qint64 unixTime, quint64 inBytes, quint64 outBytes)
{
    m_plot->addPoint({ unixTime, inBytes * 8, outBytes * 8 });
}

void GraphView::updateGraph()
{
    const qint64 unixTime = DateUtil::getUnixTime();

    // Move the graph to the current time
    addTraffic(unixTime, 0, 0);

    if (!isVisible())
        return;

    updateSpeed(unixTime - 1); // the last complete second
    updateFlag();

    m_plot->replot();
}

void GraphView::updateSpeed(qint64 unixTime)
{
    const GraphPoint point = m_plot->pointAt(unixTime);

    const QString inText = m_plot->formatSpeed(qint64(point.inBits));
    const QString outText = m_plot->formatSpeed(qint64(point.outBits));

    if (m_plot->speedVisible()) {
        m_plot->setSpeedText(inText, outText);
    }

    emit speedUpdated(inText, outText);
}

void GraphView::updateFlag()
{
    if (!m_plot->flagVisible())
        return;

    const auto fetcher = myIpFetcher();

    fetcher->fetchIfExpired();

    const quint16 country = fetcher->info().country;

    m_plot->setFlagIconPath(
            CountryRange::countryIconPath(country != 0 ? country : FORT_COUNTRY_UNKNOWN));
}

GraphPlot::ColorArray GraphView::getColors(const IniGraph &ini)
{
    GraphPlot::ColorArray colors;

    const bool dark = isDarkTheme(ini);

    for (int i = 0; i < GraphColorCount; ++i) {
        colors << ini.color(GraphColorType(i), dark);
    }

    return colors;
}
