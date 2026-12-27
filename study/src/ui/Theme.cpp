#include "Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QTimer>

#include <memory>

ThemeNotifier::ThemeNotifier(QObject *parent)
    : QObject(parent)
{
}

void ThemeNotifier::applySystemDarkMode(bool dark)
{
    Theme::setDark(dark);
}

namespace Theme {

namespace {

bool g_dark = false;

QString servicesConfPath()
{
    return QDir::homePath() + QStringLiteral("/.config/cutefish/services.conf");
}

bool readServicesConf()
{
    QSettings settings(servicesConfPath(), QSettings::IniFormat);
    return settings.value(QStringLiteral("Appearance/DarkMode"), false).toBool();
}

} // namespace

QString css(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

bool dark()
{
    return g_dark;
}

ThemeNotifier *notifier()
{
    static ThemeNotifier *instance = nullptr;
    if (!instance)
        instance = new ThemeNotifier;
    return instance;
}

void setDark(bool dark)
{
    if (g_dark == dark)
        return;
    g_dark = dark;
    if (QApplication *app = qobject_cast<QApplication *>(QCoreApplication::instance()))
        apply(app);
    else
        emit notifier()->changed();
}

void watchSystem()
{
    // A fixed theme for previews and tests: CUTEFISH_STUDY_THEME=light|dark.
    const QString forced = qEnvironmentVariable("CUTEFISH_STUDY_THEME").trimmed().toLower();
    if (forced == QStringLiteral("dark")) {
        setDark(true);
        return;
    }
    if (forced == QStringLiteral("light")) {
        setDark(false);
        return;
    }

    ThemeNotifier *target = notifier();
    bool fromBus = false;

    // Current state from the Cutefish appearance service (same source the
    // other Cutefish apps use).
    QDBusMessage request = QDBusMessage::createMethodCall(
            QStringLiteral("org.cutefish.Services"),
            QStringLiteral("/org/cutefish/Services/Appearance"),
            QStringLiteral("org.freedesktop.DBus.Properties"),
            QStringLiteral("Get"));
    request << QStringLiteral("org.cutefish.Services.Appearance") << QStringLiteral("isDarkMode");
    const QDBusMessage reply = QDBusConnection::sessionBus().call(request, QDBus::Block, 400);
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QVariant value = reply.arguments().constFirst().value<QDBusVariant>().variant();
        if (value.isValid()) {
            setDark(value.toBool());
            fromBus = true;
        }
    }
    QDBusConnection::sessionBus().connect(
            QStringLiteral("org.cutefish.Services"),
            QStringLiteral("/org/cutefish/Services/Appearance"),
            QStringLiteral("org.cutefish.Services.Appearance"),
            QStringLiteral("darkModeChanged"),
            target, SLOT(applySystemDarkMode(bool)));

    if (!fromBus)
        setDark(readServicesConf());

    // Watch the settings file too: cheap (one stat per second) and keeps the
    // mode right even if the appearance service restarts.
    auto stamp = std::make_shared<qint64>(-1);
    auto *timer = new QTimer(target);
    timer->setInterval(1200);
    QObject::connect(timer, &QTimer::timeout, target, [stamp] {
        const QFileInfo info(servicesConfPath());
        if (!info.exists())
            return;
        const qint64 now = info.lastModified().toMSecsSinceEpoch() * 1000 + info.size();
        if (now == *stamp)
            return;
        *stamp = now;
        setDark(readServicesConf());
    });
    timer->start();
}

QFont font(qreal pixelSize, int weight)
{
    QString family = QStringLiteral("Inter");
    if (!QFontDatabase::families().contains(family))
        family = QStringLiteral("Noto Sans");
    if (!QFontDatabase::families().contains(family))
        family = QStringLiteral("DejaVu Sans");
    QFont f(family);
    f.setPixelSize(qRound(pixelSize));
    f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferFullHinting);
    return f;
}

void apply(QApplication *app)
{
    if (!app)
        return;
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        app->setStyle(fusion);
    app->setFont(font(13));

    QPalette pal = app->palette();
    pal.setColor(QPalette::Window, window());
    pal.setColor(QPalette::WindowText, ink());
    pal.setColor(QPalette::Base, card());
    pal.setColor(QPalette::AlternateBase, cardAlt());
    pal.setColor(QPalette::Text, ink());
    pal.setColor(QPalette::Button, card());
    pal.setColor(QPalette::ButtonText, ink());
    pal.setColor(QPalette::Highlight, accent());
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Link, accent());
    pal.setColor(QPalette::ToolTipBase, dark() ? QColor(0x2E, 0x34, 0x40) : QColor(0x20, 0x26, 0x33));
    pal.setColor(QPalette::ToolTipText, Qt::white);
    pal.setColor(QPalette::PlaceholderText, faint());
    pal.setColor(QPalette::Disabled, QPalette::Text, faint());
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, faint());
    pal.setColor(QPalette::Disabled, QPalette::WindowText, faint());
    app->setPalette(pal);
    app->setStyleSheet(appStyleSheet());
    emit notifier()->changed();
}

QString appStyleSheet()
{
    const bool d = dark();
    const QString inkCss = css(ink());
    const QString accentCss = css(accent());
    const QString accentHoverCss = css(accentHover());
    const QString accentSoftCss = css(accentSoft());
    const QString hairlineCss = css(hairline());
    const QString cardCss = css(card());
    const QString selectedInk = d ? QStringLiteral("#9CC4FF") : QStringLiteral("#2569D9");
    const QString tooltipBg = d ? QStringLiteral("#2E3440") : QStringLiteral("#202633");
    const QString menuBg = d ? QStringLiteral("#262C37") : QStringLiteral("#FBFCFE");
    const QString menuSep = d ? QStringLiteral("#39414F") : QStringLiteral("#E1E8F3");
    const QString scrollHandle = d ? QStringLiteral("rgba(220, 228, 240, 0.32)") : QStringLiteral("rgba(107, 122, 146, 0.35)");
    const QString scrollHandleHover = d ? QStringLiteral("rgba(220, 228, 240, 0.52)") : QStringLiteral("rgba(107, 122, 146, 0.55)");
    const QString btnBg = d ? QStringLiteral("#2E3543") : QStringLiteral("#FFFFFF");
    const QString btnBorder = d ? QStringLiteral("#454E60") : QStringLiteral("#D5DEEC");
    const QString btnHover = d ? QStringLiteral("#363E4E") : QStringLiteral("#F4F7FC");
    const QString btnDisabledBg = d ? QStringLiteral("#252A34") : QStringLiteral("#EDF1F7");
    const QString btnDisabledFg = d ? QStringLiteral("#667080") : QStringLiteral("#A7AEBD");
    const QString btnDisabledBorder = d ? QStringLiteral("#2E3440") : QStringLiteral("#E1E7F0");

    QString sheet = QStringLiteral(R"QSS(
QToolTip {
    background-color: %TOOLTIPBG%;
    color: #FFFFFF;
    border: 1px solid rgba(255, 255, 255, 0.16);
    border-radius: 8px;
    padding: 6px 9px;
    font-size: 12px;
}
QMenu {
    background-color: %MENUBG%;
    border: 1px solid %HAIRLINE%;
    border-radius: 10px;
    padding: 6px;
}
QMenu::item {
    padding: 6px 22px 6px 12px;
    border-radius: 7px;
    color: %INK%;
}
QMenu::item:selected {
    background-color: %ACCENTSOFT%;
    color: %SELECTEDINK%;
}
QMenu::item:disabled { color: %FAINT%; }
QMenu::separator {
    height: 1px;
    background: %MENUSEP%;
    margin: 5px 8px;
}
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: %SCROLLHANDLE%;
    border-radius: 3px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover { background: %SCROLLHANDLEHOVER%; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QDialog QPushButton, QMessageBox QPushButton {
    background: %BTNBG%;
    color: %INK%;
    border: 1px solid %BTNBORDER%;
    border-radius: 8px;
    padding: 6px 16px;
    font-weight: 600;
    min-width: 68px;
}
QDialog QPushButton:hover, QMessageBox QPushButton:hover { background: %BTNHOVER%; border-color: %ACCENT%; }
QDialog QPushButton:pressed, QMessageBox QPushButton:pressed { background: %ACCENTSOFT%; border-color: %ACCENT%; }
QDialog QPushButton:default, QMessageBox QPushButton:default {
    background: %ACCENT%; color: #FFFFFF; border-color: %ACCENT%;
}
QDialog QPushButton:default:hover, QMessageBox QPushButton:default:hover { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QDialog QPushButton:disabled, QMessageBox QPushButton:disabled { background: %BTNDISABLEDBG%; color: %BTNDISABLEDFG%; border-color: %BTNDISABLEDBORDER%; }
QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: %SCROLLHANDLE%;
    border-radius: 3px;
    min-width: 28px;
}
QScrollBar::handle:horizontal:hover { background: %SCROLLHANDLEHOVER%; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
)QSS");
    sheet.replace(QStringLiteral("%TOOLTIPBG%"), tooltipBg);
    sheet.replace(QStringLiteral("%MENUBG%"), menuBg);
    sheet.replace(QStringLiteral("%MENUSEP%"), menuSep);
    sheet.replace(QStringLiteral("%HAIRLINE%"), hairlineCss);
    sheet.replace(QStringLiteral("%SELECTEDINK%"), selectedInk);
    sheet.replace(QStringLiteral("%SCROLLHANDLEHOVER%"), scrollHandleHover);
    sheet.replace(QStringLiteral("%SCROLLHANDLE%"), scrollHandle);
    sheet.replace(QStringLiteral("%BTNDISABLEDBORDER%"), btnDisabledBorder);
    sheet.replace(QStringLiteral("%BTNDISABLEDFG%"), btnDisabledFg);
    sheet.replace(QStringLiteral("%BTNDISABLEDBG%"), btnDisabledBg);
    sheet.replace(QStringLiteral("%BTNBORDER%"), btnBorder);
    sheet.replace(QStringLiteral("%BTNHOVER%"), btnHover);
    sheet.replace(QStringLiteral("%BTNBG%"), btnBg);
    sheet.replace(QStringLiteral("%ACCENTSOFT%"), accentSoftCss);
    sheet.replace(QStringLiteral("%ACCENTHOVER%"), accentHoverCss);
    sheet.replace(QStringLiteral("%ACCENT%"), accentCss);
    sheet.replace(QStringLiteral("%FAINT%"), css(faint()));
    sheet.replace(QStringLiteral("%INK%"), inkCss);

    if (d) {
        // Generic form fields in dark mode. Pages with their own detailed style
        // sheets override these rules.
        sheet += QStringLiteral(R"QSS(
QLineEdit, QSpinBox, QDoubleSpinBox, QDateEdit, QTimeEdit, QComboBox, QPlainTextEdit {
    background: #2C3340;
    color: #E8ECF3;
    border: 1px solid #3A4252;
    border-radius: 8px;
    padding: 4px 8px;
    selection-background-color: #2F7CF6;
    selection-color: #FFFFFF;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QDateEdit:focus, QTimeEdit:focus, QComboBox:focus, QPlainTextEdit:focus {
    border-color: #4C93FF;
}
QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled, QDateEdit:disabled, QTimeEdit:disabled {
    color: #667080;
}
QComboBox QAbstractItemView {
    background: #262C37;
    color: #E8ECF3;
    border: 1px solid #3A4252;
    selection-background-color: #2F7CF6;
    selection-color: #FFFFFF;
    outline: 0;
}
QCheckBox, QRadioButton, QLabel { color: #E8ECF3; }
QCalendarWidget QWidget { alternate-background-color: #2D3441; }
QCalendarWidget QAbstractItemView { background: #262C37; color: #E8ECF3; selection-background-color: #2F7CF6; selection-color: #FFFFFF; }
QTabWidget::pane { border: 1px solid #3A4252; }
QTabBar::tab { background: transparent; color: #A3ADBE; padding: 6px 12px; }
QTabBar::tab:selected { color: #E8ECF3; border-bottom: 2px solid #4C93FF; }
QTableWidget, QTableView, QTreeView, QListView {
    background: #262C37;
    alternate-background-color: #2D3441;
    color: #E8ECF3;
    border: 1px solid #3A4252;
    selection-background-color: #2F7CF6;
    selection-color: #FFFFFF;
}
QHeaderView::section { background: #2D3441; color: #A3ADBE; border: none; border-bottom: 1px solid #3A4252; padding: 4px 8px; }
QGroupBox { color: #E8ECF3; border: 1px solid #3A4252; border-radius: 8px; margin-top: 10px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }
)QSS");
    }
    return sheet;
}

} // namespace Theme
