// Shared painted controls for the Planner and Home pages of Cutefish Study.
#ifndef CUTEFISH_STUDY_PLANNER_STYLE_H
#define CUTEFISH_STUDY_PLANNER_STYLE_H

#include <QAbstractButton>
#include <QColor>
#include <QDate>
#include <QFont>
#include <QString>
#include <QTime>
#include <QWidget>

#include "StudyStore.h"
#include "../ui/Theme.h"

namespace plannerui {

// The palette follows the system light/dark mode (see Theme).
inline QColor ink() { return Theme::ink(); }
inline QColor muted() { return Theme::muted(); }
inline QColor faint() { return Theme::faint(); }
inline QColor accent() { return Theme::accent(); }
inline QColor accentHover() { return Theme::accentHover(); }
inline QColor accentSoft() { return Theme::accentSoft(); }
inline QColor hairline() { return Theme::hairline(); }
inline QColor page() { return Theme::window(); }
inline QColor success() { return Theme::success(); }
inline QColor warning() { return Theme::warning(); }
inline QColor danger() { return Theme::danger(); }
inline bool dark() { return Theme::dark(); }

QFont uiFont(int pixelSize, int weight = 400);

QString prettyDate(const QDate &date, bool withWeekday = true);
QString countdownText(const QDate &date, const QDate &today);
QString initialGreeting();

// A flat pill button with a soft pressed size step and a real focus ring.
class SoftButton final : public QAbstractButton
{
    Q_OBJECT
public:
    enum class Kind { Primary, Secondary, Ghost, Danger };

    explicit SoftButton(const QString &text, Kind kind = Kind::Secondary, QWidget *parent = nullptr);

    void setKind(Kind kind);
    Kind kind() const { return m_kind; }
    void setLeadingGlyph(const QString &glyph);
    void setCompact(bool compact);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    Kind m_kind = Kind::Secondary;
    QString m_glyph;
    bool m_compact = false;
    bool m_hovered = false;
};

// A rounded Cutefish surface: mostly opaque white, hairline, soft lift.
class GlassCard final : public QWidget
{
    Q_OBJECT
public:
    explicit GlassCard(QWidget *parent = nullptr, int radius = 16);

    int cardRadius() const { return m_radius; }
    void setTint(const QColor &tint);
    void setCardPadding(int horizontal, int vertical);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_radius = 16;
    QColor m_tint;
    bool m_customTint = false;
};

// Small circular tick used for tasks on the Today card and day agenda.
class CheckCircle final : public QAbstractButton
{
    Q_OBJECT
public:
    explicit CheckCircle(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;

private:
    bool m_hovered = false;
};

// Clickable event row used by the dashboard and planner agendas.
class EventRow final : public QAbstractButton
{
    Q_OBJECT
public:
    explicit EventRow(const StudyEvent &event, bool showDate = false, QWidget *parent = nullptr);

    int eventId() const { return m_id; }
    void setEvent(const StudyEvent &event);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    int m_id = -1;
    QString m_title;
    QString m_kind;
    QString m_subject;
    QString m_location;
    QDate m_date;
    QTime m_start;
    QTime m_end;
    bool m_done = false;
    bool m_showDate = false;
    bool m_hovered = false;
};

} // namespace plannerui

#endif
