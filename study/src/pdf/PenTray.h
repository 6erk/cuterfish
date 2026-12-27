// OneNote-style pen tray: pens, highlighters and an eraser drawn as real
// objects that you pick up with a click, instead of plain text buttons.
#pragma once

#include <QColor>
#include <QVector>
#include <QWidget>

class PenTray : public QWidget
{
    Q_OBJECT
public:
    enum class Kind { Pen, Highlighter, Eraser };

    struct PenInfo {
        Kind kind = Kind::Pen;
        QColor color = QColor(QStringLiteral("#1B1F2A"));
        double width = 1.4;   // points: ink stroke width, eraser diameter
        QString name;
        QString tip;
    };

    explicit PenTray(QWidget *parent = nullptr);

    int count() const { return int(m_pens.size()); }
    const PenInfo &pen(int index) const { return m_pens.at(index); }
    int activeIndex() const { return m_active; }
    void setActiveIndex(int index);
    // First pen of a kind, or -1.
    int penIndex(Kind kind) const;
    // Centre of the slot of one pen, in widget coordinates.
    QPoint itemCenter(int index) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void penPicked(int index);     // the user clicked this pen in the tray
    void penAdjusted(int index);   // thickness changed through the right-click menu

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    bool event(QEvent *event) override;

private:
    QRectF itemRect(int index) const;
    int indexAt(const QPointF &pos) const;
    void paintPen(QPainter &p, const QRectF &item, const PenInfo &pen, double lift) const;

    QVector<PenInfo> m_pens;
    int m_active = -1;
    int m_hover = -1;
};
