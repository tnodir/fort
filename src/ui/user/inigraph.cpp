#include "inigraph.h"

#include <util/ini/mapsettings.h>

namespace {

// Sync with GraphColorType: light, dark
inline constexpr const char *graphColorKeys[][2] = {
    { "color", "darkColor" },
    { "borderColor", "darkBorderColor" },
    { "colorIn", "darkColorIn" },
    { "colorOut", "darkColorOut" },
    { "totalColor", "darkTotalColor" },
    { "axisColor", "darkAxisColor" },
    { "tickLabelColor", "darkTickLabelColor" },
    { "labelColor", "darkLabelColor" },
    { "gridColor", "darkGridColor" },
};

static_assert(std::size(graphColorKeys) == GraphColorCount,
        "Missing a GraphColorType in graphColorKeys[]");

struct GraphFontInfo
{
    const char *key;
    int size;
};

// Sync with GraphFontType
inline constexpr GraphFontInfo graphFontInfos[] = {
    { "tickLabelFont", 9 },
    { "speedLabelFont", 10 },
};

static_assert(
        std::size(graphFontInfos) == GraphFontCount, "Missing a GraphFontType in graphFontInfos[]");

GraphDefaults taskbarDefaults()
{
    GraphDefaults d;
    d.yAxisLabels = false;
    d.showSpeed = true;
    d.showInTaskbar = true;
    d.speedInside = false;
    d.axisLines = 0;
    d.speedPosition = GraphSideLeft;
    d.graphType = GraphTypeLine;
    d.name = QT_TRANSLATE_NOOP("GraphTypes", "Taskbar");

    for (QColor &color : d.colors[GraphColorBg]) {
        color = Qt::transparent;
    }

    return d;
}

}

IniGraph::IniGraph(MapSettings &ini, int graphId) :
    m_graphId(graphId), m_ini(ini), m_group(groupName(graphId))
{
}

QString IniGraph::groupName(int graphId)
{
    const QString name("graphWindow");

    return (graphId == 0) ? name : name + QString::number(graphId);
}

const std::array<GraphDefaults, GraphDefaultsCount> &IniGraph::defaultsList()
{
    static const auto list = std::to_array<GraphDefaults>({
            GraphDefaults(),
            taskbarDefaults(),
    });

    static_assert(std::tuple_size_v<decltype(list)> == GraphDefaultsCount,
            "Missing a GraphDefaultsType in defaultsList()");

    return list;
}

void IniGraph::setDefaults(const GraphDefaults &d)
{
    setHideOnClose(d.hideOnClose);
    setAlwaysOnTop(d.alwaysOnTop);
    setFrameless(d.frameless);
    setClickThrough(d.clickThrough);
    setHideOnHover(d.hideOnHover);
    setYAxisLabels(d.yAxisLabels);
    setShowSpeed(d.showSpeed);
    setShowFlag(d.showFlag);
    setAnimation(d.animation);
    setAxisTicks(d.axisTicks);
    setGridLines(d.gridLines);
    setShowInTaskbar(d.showInTaskbar);
    setSpeedInside(d.speedInside);
    setSpeedSwapped(d.speedSwapped);
    setShowGraph(d.showGraph);
    setShowTotal(d.showTotal);
    setShowIn(d.showIn);
    setShowOut(d.showOut);

    setTheme(d.theme);
    setSpeedPosition(d.speedPosition);
    setGraphType(d.graphType);

    setAxisLines(d.axisLines);
    setOpacity(d.opacity);
    setHoverOpacity(d.hoverOpacity);
    setBorderWidth(d.borderWidth);
    setTaskbarWidth(d.taskbarWidth);
    setMaxSeconds(d.maxSeconds);
    setFixedSpeed(d.fixedSpeed);
    setTrafUnit(d.trafUnit);
    setSpeedFixedUnit(d.speedFixedUnit);
    setSpeedPrecision(d.speedPrecision);
    setBarWidth(d.barWidth);

    for (int type = 0; type < GraphColorCount; ++type) {
        for (const bool dark : { false, true }) {
            setColor(GraphColorType(type), dark, d.colors[type][dark]);
        }
    }
}

void IniGraph::remove()
{
    m_ini.removeGroup(m_group);
}

const char *IniGraph::colorKey(GraphColorType type, bool dark)
{
    return graphColorKeys[type][dark];
}

QColor IniGraph::color(GraphColorType type, bool dark) const
{
    return valueColor(colorKey(type, dark), defaults().colors[type][dark]);
}

void IniGraph::setColor(GraphColorType type, bool dark, const QColor &v)
{
    setColorValue(colorKey(type, dark), v);
}

QFont IniGraph::fontDefault(GraphFontType type, const QFont &baseFont)
{
    QFont font = baseFont;
    font.setPointSize(graphFontInfos[type].size);
    font.setWeight(QFont::DemiBold);

    return font;
}

QFont IniGraph::font(GraphFontType type, const QFont &baseFont) const
{
    QFont font = fontDefault(type, baseFont);

    QString text = value(graphFontInfos[type].key).toString();
#if QT_VERSION < QT_VERSION_CHECK(6, 7, 0)
    // Qt 6.7+ appends the features' and variable axes' counts, rejected by the older Qt
    text = text.section(',', 0, 16);
#endif
    if (!text.isEmpty()) {
        font.fromString(text);
    }

    return font;
}

void IniGraph::setFont(GraphFontType type, const QFont &v, const QFont &baseFont)
{
    // The default font isn't saved to follow the base font's change
    const bool isDefault = (v == fontDefault(type, baseFont));

    setValue(graphFontInfos[type].key, isDefault ? QString() : v.toString());
}

QString IniGraph::key(const char *name) const
{
    return m_group + '/' + QLatin1String(name);
}

QVariant IniGraph::value(const char *name) const
{
    return m_ini.value(key(name));
}

void IniGraph::setValue(const char *name, const QVariant &v)
{
    m_ini.setValue(key(name), v);
}

int IniGraph::valueInt(const char *name, int defaultValue) const
{
    return m_ini.valueInt(key(name), defaultValue);
}

bool IniGraph::valueBool(const char *name, bool defaultValue) const
{
    return m_ini.valueBool(key(name), defaultValue);
}

QColor IniGraph::valueColor(const char *name, const QColor &defaultValue) const
{
    return m_ini.valueColor(key(name), defaultValue);
}

void IniGraph::setColorValue(const char *name, const QColor &v)
{
    m_ini.setColor(key(name), v);
}
