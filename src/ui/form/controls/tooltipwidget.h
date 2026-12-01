#ifndef TOOLTIPWIDGET_H
#define TOOLTIPWIDGET_H

#include <QWidget>

// A window of the tooltip's look, shown without activation
class ToolTipWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ToolTipWidget(QWidget *parent = nullptr);

    // The rect moved inside the bounds, else to their top-left
    static QRect boundedRect(const QRect &rect, const QRect &bounds);

    // Inside the bounds, next to the anchor on the first edge where it doesn't cover the anchor,
    // else on the first edge
    static QRect popupRect(const QRect &anchor, const QSize &size, const QList<Qt::Edge> &edges,
            const QRect &bounds);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void setupLook();
};

#endif // TOOLTIPWIDGET_H
