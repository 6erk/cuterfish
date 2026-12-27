// Cutefish shell controls: flat capsule toggles, navigation rail, window
// buttons and the per-page toggle cluster.
#pragma once

#include "Icons.h"

#include <QAbstractButton>
#include <QLabel>
#include <QWidget>

class GlassButton : public QAbstractButton
{
    Q_OBJECT
public:
    explicit GlassButton(Icon icon, const QString &text, QWidget *parent = nullptr);

    void setIcon(Icon icon);
    void setText(const QString &text);
    QString text() const { return m_text; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    Icon m_icon;
    QString m_text;
};

class NavButton : public QAbstractButton
{
    Q_OBJECT
public:
    NavButton(Icon icon, const QString &label, const QString &tooltip, QWidget *parent = nullptr);

    void setActive(bool active);
    bool isActive() const { return m_active; }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    Icon m_icon;
    QString m_label;
    bool m_active = false;
};

class NavRail : public QWidget
{
    Q_OBJECT
public:
    enum PageId { Home = 0, Notes = 1, Planner = 2, Pdf = 3 };

    explicit NavRail(QWidget *parent = nullptr);

    void setCurrent(PageId page);
    PageId current() const { return m_current; }
    void setCalculatorOn(bool on);
    // Expanded: the full rail. Collapsed: a slim strip that keeps only the
    // sidebar toggle button at the top, so the button always sits on the
    // sidebar and never in a page's top row.
    void setExpanded(bool expanded);
    bool isExpanded() const { return m_expanded; }

signals:
    void pageRequested(PageId page);
    void calculatorRequested();
    void sidebarToggleRequested();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    PageId m_current = Home;
    class QVBoxLayout *m_layout = nullptr;
    GlassButton *m_toggle = nullptr;
    QWidget *m_rule = nullptr;
    NavButton *m_home = nullptr;
    NavButton *m_notes = nullptr;
    NavButton *m_planner = nullptr;
    NavButton *m_pdf = nullptr;
    NavButton *m_calc = nullptr;
    bool m_expanded = true;
};

// Two small Cutefish toggles (Calculator, Buffy). Every page puts one of these
// into its own top row, so the app needs no separate header bar. The sidebar
// toggle is not here: it lives on the sidebar itself (NavRail).
class ShellToggles : public QWidget
{
    Q_OBJECT
public:
    explicit ShellToggles(QWidget *parent = nullptr);

    void setState(bool calculatorVisible, bool helperVisible);

signals:
    void calculatorToggleRequested();
    void helperToggleRequested();

private:
    GlassButton *m_calcButton = nullptr;
    GlassButton *m_helperButton = nullptr;
};

// The round Cutefish window controls (minimize, maximize / restore, close),
// drawn in the app like the shell's plates on Aeri.
class WindowButtons : public QWidget
{
    Q_OBJECT
public:
    explicit WindowButtons(QWidget *parent = nullptr);

    void setMaximized(bool maximized);
    QSize sizeHint() const override;

signals:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

private:
    class PlateButton;
    PlateButton *m_minimize = nullptr;
    PlateButton *m_maximize = nullptr;
    PlateButton *m_close = nullptr;
};
