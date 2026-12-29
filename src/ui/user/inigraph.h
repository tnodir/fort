#ifndef INIGRAPH_H
#define INIGRAPH_H

#include <QColor>
#include <QFont>
#include <QRect>
#include <QVariant>

#include <array>

#include <form/graph/graph_types.h>

class MapSettings;

struct GraphDefaults
{
    bool hideOnClose = false;
    bool alwaysOnTop = true;
    bool frameless = false;
    bool clickThrough = false;
    bool hideOnHover = false;
    bool yAxisLabels = true;
    bool showSpeed = false;
    bool showFlag = false;
    bool animation = false;
    bool axisTicks = false;
    bool gridLines = true;
    bool showInTaskbar = false;
    bool speedInside = true;
    bool speedSwapped = false;
    bool showGraph = true;
    bool showTotal = false;
    bool showIn = true;
    bool showOut = true;

    GraphTheme theme = GraphThemeSystem;
    GraphSide speedPosition = GraphSideTop;
    GraphType graphType = GraphTypeColumn;

    int axisLines = GraphTypes::axisLineMask(GraphSideLeft);
    int opacity = 90;
    int hoverOpacity = 95;
    int borderWidth = 0;
    int taskbarWidth = 200;
    int maxSeconds = 500;
    int fixedSpeed = 0;
    int trafUnit = 0;
    int speedFixedUnit = 0;
    int speedPrecision = 0;
    int barWidth = 5;

    const char *name = QT_TRANSLATE_NOOP("GraphTypes", "Window");

    // Sync with GraphColorType: light, dark
    QColor colors[GraphColorCount][2] = {
        { QColor(255, 255, 255), QColor(56, 56, 56) },
        { QColor(108, 108, 108), QColor(141, 141, 141) },
        { QColor(52, 196, 84), QColor(52, 196, 84) },
        { QColor(235, 71, 63), QColor(235, 71, 63) },
        { QColor(245, 184, 0), QColor(245, 184, 0) },
        { QColor(108, 108, 108), QColor(141, 141, 141) },
        { QColor(0, 0, 0), QColor(248, 248, 248) },
        { QColor(33, 33, 33), QColor(248, 248, 248) },
        { QColor(141, 141, 141), QColor(108, 108, 108) },
    };
};

class IniGraph
{
public:
    static constexpr int maxCount = 8;

    explicit IniGraph(MapSettings &ini, int graphId = 0);

    int graphId() const { return m_graphId; }
    MapSettings &ini() const { return m_ini; }
    const QString &group() const { return m_group; }

    static QString groupName(int graphId);

    // Sync with GraphDefaultsType
    static const std::array<GraphDefaults, GraphDefaultsCount> &defaultsList();

    static const GraphDefaults &defaults(GraphDefaultsType type = GraphDefaultsWindow)
    {
        return defaultsList()[type];
    }

    // Writes all the options of the defaults, except the name
    void setDefaults(const GraphDefaults &d);

    // Removes the graph's options
    void remove();

    QString name() const { return value("name").toString(); }
    void setName(const QString &v) { setValue("name", v); }

    bool hideOnClose() const { return valueBool("hideOnClose", defaults().hideOnClose); }
    void setHideOnClose(bool on) { setValue("hideOnClose", on); }

    bool visible() const { return valueBool("visible"); }
    void setVisible(bool on) { setValue("visible", on); }

    QRect geometry() const { return value("geometry").toRect(); }
    void setGeometry(const QRect &v) { setValue("geometry", v); }

    bool maximized() const { return valueBool("maximized"); }
    void setMaximized(bool on) { setValue("maximized", on); }

    bool alwaysOnTop() const { return valueBool("alwaysOnTop", defaults().alwaysOnTop); }
    void setAlwaysOnTop(bool on) { setValue("alwaysOnTop", on); }

    bool frameless() const { return valueBool("frameless", defaults().frameless); }
    void setFrameless(bool on) { setValue("frameless", on); }

    bool clickThrough() const { return valueBool("clickThrough", defaults().clickThrough); }
    void setClickThrough(bool on) { setValue("clickThrough", on); }

    bool hideOnHover() const { return valueBool("hideOnHover", defaults().hideOnHover); }
    void setHideOnHover(bool on) { setValue("hideOnHover", on); }

    bool yAxisLabels() const { return valueBool("yAxisLabels", defaults().yAxisLabels); }
    void setYAxisLabels(bool on) { setValue("yAxisLabels", on); }

    bool showSpeed() const { return valueBool("showSpeed", defaults().showSpeed); }
    void setShowSpeed(bool on) { setValue("showSpeed", on); }

    // The flag of the public IP address's country
    bool showFlag() const { return valueBool("showFlag", defaults().showFlag); }
    void setShowFlag(bool on) { setValue("showFlag", on); }

    bool animation() const { return valueBool("animation", defaults().animation); }
    void setAnimation(bool on) { setValue("animation", on); }

    int axisLines() const { return valueInt("axisLines", defaults().axisLines); }
    void setAxisLines(int v) { setValue("axisLines", v); }

    bool axisTicks() const { return valueBool("axisTicks", defaults().axisTicks); }
    void setAxisTicks(bool on) { setValue("axisTicks", on); }

    bool gridLines() const { return valueBool("gridLines", defaults().gridLines); }
    void setGridLines(bool on) { setValue("gridLines", on); }

    int opacity() const { return valueInt("opacity", defaults().opacity); }
    void setOpacity(int v) { setValue("opacity", v); }

    int hoverOpacity() const { return valueInt("hoverOpacity", defaults().hoverOpacity); }
    void setHoverOpacity(int v) { setValue("hoverOpacity", v); }

    // px
    int borderWidth() const { return valueInt("borderWidth", defaults().borderWidth); }
    void setBorderWidth(int v) { setValue("borderWidth", v); }

    bool showInTaskbar() const { return valueBool("showInTaskbar", defaults().showInTaskbar); }
    void setShowInTaskbar(bool on) { setValue("showInTaskbar", on); }

    // At 100% scale, px
    int taskbarWidth() const { return valueInt("taskbarWidth", defaults().taskbarWidth); }
    void setTaskbarWidth(int v) { setValue("taskbarWidth", v); }

    int maxSeconds() const { return valueInt("maxSeconds", defaults().maxSeconds); }
    void setMaxSeconds(int v) { setValue("maxSeconds", v); }

    int fixedSpeed() const { return valueInt("fixedSpeed", defaults().fixedSpeed); }
    void setFixedSpeed(int v) { setValue("fixedSpeed", v); }

    int trafUnit() const { return valueInt("trafUnit", defaults().trafUnit); }
    void setTrafUnit(int v) { setValue("trafUnit", v); }

    // 0: adaptive, else the unit's power + 1
    int speedFixedUnit() const { return valueInt("speedFixedUnit", defaults().speedFixedUnit); }
    void setSpeedFixedUnit(int v) { setValue("speedFixedUnit", v); }

    // 0: automatic, else the digits after the decimal point + 1
    int speedPrecision() const { return valueInt("speedPrecision", defaults().speedPrecision); }
    void setSpeedPrecision(int v) { setValue("speedPrecision", v); }

    int theme() const { return valueInt("theme", defaults().theme); }
    void setTheme(int v) { setValue("theme", v); }

    static const char *colorKey(GraphColorType type, bool dark);

    QColor color(GraphColorType type, bool dark) const;
    void setColor(GraphColorType type, bool dark, const QColor &v);

    // The default font is the base font of the type's size, demi-bold
    static QFont fontDefault(GraphFontType type, const QFont &baseFont);
    QFont font(GraphFontType type, const QFont &baseFont) const;
    void setFont(GraphFontType type, const QFont &v, const QFont &baseFont);

    int speedPosition() const { return valueInt("speedPosition", defaults().speedPosition); }
    void setSpeedPosition(int v) { setValue("speedPosition", v); }

    bool speedInside() const { return valueBool("speedInside", defaults().speedInside); }
    void setSpeedInside(bool on) { setValue("speedInside", on); }

    // The upload speed before the download one
    bool speedSwapped() const { return valueBool("speedSwapped", defaults().speedSwapped); }
    void setSpeedSwapped(bool on) { setValue("speedSwapped", on); }

    bool showGraph() const { return valueBool("showGraph", defaults().showGraph); }
    void setShowGraph(bool on) { setValue("showGraph", on); }

    int graphType() const { return valueInt("graphType", defaults().graphType); }
    void setGraphType(int v) { setValue("graphType", v); }

    int barWidth() const { return valueInt("barWidth", defaults().barWidth); }
    void setBarWidth(int v) { setValue("barWidth", v); }

    bool showTotal() const { return valueBool("showTotal", defaults().showTotal); }
    void setShowTotal(bool on) { setValue("showTotal", on); }

    bool showIn() const { return valueBool("showIn", defaults().showIn); }
    void setShowIn(bool on) { setValue("showIn", on); }

    bool showOut() const { return valueBool("showOut", defaults().showOut); }
    void setShowOut(bool on) { setValue("showOut", on); }

private:
    QString key(const char *name) const;

    QVariant value(const char *name) const;
    void setValue(const char *name, const QVariant &v);

    int valueInt(const char *name, int defaultValue) const;
    bool valueBool(const char *name, bool defaultValue = false) const;

    QColor valueColor(const char *name, const QColor &defaultValue) const;
    void setColorValue(const char *name, const QColor &v);

private:
    int m_graphId = 0;

    MapSettings &m_ini;

    QString m_group;
};

#endif // INIGRAPH_H
