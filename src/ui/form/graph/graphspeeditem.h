#ifndef GRAPHSPEEDITEM_H
#define GRAPHSPEEDITEM_H

#include <QGraphicsRectItem>

#include <utility>

class QGraphicsPathItem;
class QGraphicsPixmapItem;
class QGraphicsSimpleTextItem;

// The text speed: the in and out texts after their arrows, in a line or in two rows,
// the out one first if swapped; the country's flag before them
class GraphSpeedItem : public QGraphicsRectItem
{
public:
    explicit GraphSpeedItem(QGraphicsItem *parent = nullptr);

    bool textVisible() const { return m_textVisible; }
    void setTextVisible(bool v);

    // Empty: no flag
    const QString &flagIconPath() const { return m_flagIconPath; }
    void setFlagIconPath(const QString &v);

    // Returns true if the widest text shown is widened
    bool setText(const QString &inText, const QString &outText);

    // The arrows are colored by their bars
    void setColors(const QColor &bgColor, const QColor &inColor, const QColor &outColor,
            const QColor &textColor);

    // The background covers the graph under the texts
    void setBackgroundVisible(bool v);

    void setTextFont(const QFont &font);

    void setSwapped(bool v) { m_swapped = v; }

    // By the widest speed text of the default precision, or the widest one shown if wider:
    // the graph moves only when the shown text is widened
    qreal rowsWidth() const;

    // Of the text or the flag
    qreal lineHeight() const;

    // Lays out the texts and sets the box's rectangle by their size
    QSizeF layout(bool rows);

private:
    struct Part
    {
        QGraphicsItem *arrow = nullptr;
        QGraphicsItem *text = nullptr;
    };

    // In the shown order
    std::pair<Part, Part> orderedParts() const;

    // By the font: the empty text has no height
    qreal textHeight() const;

    // The texts' left side
    qreal textLeft() const;

    void updateVisible();
    void updateFlag();
    void updateBackground();

    void setupArrows(const QFont &font);

    QSizeF layoutTexts(bool rows);
    QSizeF layoutLine();
    QSizeF layoutRows();

private:
    bool m_textVisible = true;
    bool m_swapped = false;
    bool m_backgroundVisible = true;

    qreal m_spacing = 0; // between the in and out texts
    qreal m_textWidth = 0; // of the widest text shown since the font's change

    QGraphicsPixmapItem *m_flag = nullptr;
    QGraphicsPathItem *m_inArrow = nullptr;
    QGraphicsSimpleTextItem *m_inText = nullptr;
    QGraphicsPathItem *m_outArrow = nullptr;
    QGraphicsSimpleTextItem *m_outText = nullptr;

    QColor m_bgColor;

    QString m_flagIconPath;
};

#endif // GRAPHSPEEDITEM_H
