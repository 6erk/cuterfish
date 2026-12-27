// Month calendar with exam markers, shared by the home page and the planner.
#ifndef CUTEFISH_STUDY_CALENDAR_WIDGET_H
#define CUTEFISH_STUDY_CALENDAR_WIDGET_H

#include <QDate>
#include <QHash>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QVector>
#include <QWidget>

#include "StudyStore.h"

class CalendarWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CalendarWidget(StudyStore *store, QWidget *parent = nullptr);

    void setMonth(const QDate &anyDayInMonth);
    QDate month() const { return m_month; }
    void setCompact(bool compact);
    bool isCompact() const { return m_compact; }
    void setSelectedDate(const QDate &date);
    QDate selectedDate() const { return m_selected; }
    void refresh();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void dateSelected(const QDate &date);
    void eventActivated(int id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct Pill {
        QRectF rect;
        int eventId = -1;
    };
    enum class Action { None, Prev, Next, Today };

    void rebuildLayout() const;
    void invalidate();
    void changeMonth(int delta);
    void activateDay(const QDate &date);
    int cellAt(const QPointF &pos) const;
    Action actionAt(const QPointF &pos) const;

    StudyStore *m_store = nullptr;
    QDate m_month;
    QDate m_selected;
    bool m_compact = false;
    int m_hoverCell = -1;
    int m_hoverEventId = -1;
    Action m_hoverAction = Action::None;

    mutable bool m_layoutDirty = true;
    mutable QRectF m_cardRect;
    mutable QRectF m_headerRect;
    mutable QRectF m_gridRect;
    mutable QRectF m_prevRect;
    mutable QRectF m_nextRect;
    mutable QRectF m_todayRect;
    mutable QRectF m_titleRect;
    mutable QVector<QRectF> m_cellRects;
    mutable QVector<QDate> m_cellDates;
    mutable QVector<QVector<Pill>> m_pills;
    mutable QHash<QDate, QList<StudyEvent>> m_eventsByDay;
};

#endif
