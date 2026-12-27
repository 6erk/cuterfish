// Cutefish Study visual tokens and application palette.
#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>

class QApplication;

// Emits changed() when the Cutefish system switches between light and dark
// mode, so every page can restyle itself.
class ThemeNotifier : public QObject
{
    Q_OBJECT
public:
    explicit ThemeNotifier(QObject *parent = nullptr);

public slots:
    // Connected to org.cutefish.Services.Appearance darkModeChanged.
    void applySystemDarkMode(bool dark);

signals:
    void changed();
};

namespace Theme {

bool dark();
void setDark(bool dark);
ThemeNotifier *notifier();
// Follows the system appearance: reads the current mode from the Cutefish
// appearance service and keeps watching for changes (D-Bus signal, with the
// settings file as a fallback).
void watchSystem();

inline QColor ink() { return dark() ? QColor(0xE8, 0xEC, 0xF3) : QColor(0x1B, 0x1F, 0x2A); }
inline QColor muted() { return dark() ? QColor(0xA3, 0xAD, 0xBE) : QColor(0x66, 0x70, 0x85); }
inline QColor faint() { return dark() ? QColor(0x7E, 0x88, 0x99) : QColor(0x98, 0xA2, 0xB3); }
inline QColor accent() { return dark() ? QColor(0x4C, 0x93, 0xFF) : QColor(0x2F, 0x7C, 0xF6); }
inline QColor accentHover() { return dark() ? QColor(0x66, 0xA3, 0xFF) : QColor(0x25, 0x69, 0xD9); }
inline QColor accentSoft() { return dark() ? QColor(0x24, 0x33, 0x4F) : QColor(0xE8, 0xF0, 0xFE); }
inline QColor window() { return dark() ? QColor(0x1B, 0x1F, 0x27) : QColor(0xEE, 0xF3, 0xFA); }
inline QColor card() { return dark() ? QColor(0x26, 0x2C, 0x37) : QColor(0xFF, 0xFF, 0xFF); }
inline QColor cardAlt() { return dark() ? QColor(0x2D, 0x34, 0x41) : QColor(0xF5, 0xF8, 0xFD); }
inline QColor sidebar() { return dark() ? QColor(0x20, 0x25, 0x2F) : QColor(0xE6, 0xED, 0xF7); }
inline QColor hairline() { return dark() ? QColor(0x3A, 0x42, 0x52) : QColor(0xD5, 0xDE, 0xEC); }
inline QColor success() { return QColor(0x2E, 0x9E, 0x6B); }
inline QColor warning() { return QColor(0xE4, 0x9A, 0x21); }
inline QColor danger() { return QColor(0xD9, 0x53, 0x4F); }

// "#rrggbb" for style sheets.
QString css(const QColor &color);

QFont font(qreal pixelSize, int weight = QFont::Normal);
void apply(QApplication *app);
QString appStyleSheet();

} // namespace Theme
