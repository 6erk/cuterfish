// Small native line icons drawn with QPainter, so no icon theme is required.
#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QRectF>

class QPainter;

enum class Icon {
    Home,
    Notes,
    Planner,
    Pdf,
    Calculator,
    Sidebar,
    Menu,
    Plus,
    Search,
    Close,
    Check,
    Clock,
    Folder,
    Sparkles,
    ChevronLeft,
    ChevronRight,
    Calendar,
    BookOpen,
    Target,
    Download,
    More,
    // Window controls (cutefish plates).
    Minimize,
    Maximize,
    Restore,
    // PDF editor tools and actions.
    Select,
    Underline,
    Strike,
    StickyNote,
    TextBox,
    Rectangle,
    Ellipse,
    Signature,
    Undo,
    Redo,
    ZoomIn,
    ZoomOut,
    FitWidth,
    Save,
    SaveAs,
    OpenFolder,
    Rotate,
    ArrowUp,
    ArrowDown,
    Trash,
    Extract,
    InsertPage,
    // Notes editor toolbar.
    Bold,
    Italic,
    Heading1,
    Heading2,
    BulletList,
    Checklist,
    Quote,
    Table,
    Math,
    Link,
    Code,
    // PDF view modes.
    SinglePage,
    TwoPages,
    // Page thumbnails shelf (the PDF "Pages" toggle).
    Pages,
};

void paintIcon(QPainter *painter, const QRectF &rect, Icon icon, const QColor &color, qreal stroke = 1.8);
// Same icon, cached on the current device pixel grid so it stays crisp and
// sharp at every scale. Use this for painted widgets.
void drawIcon(QPainter *painter, const QRect &rect, Icon icon, const QColor &color, qreal stroke = 1.8);
QIcon makeIcon(Icon icon, const QColor &color);
// Two-state icon: `color` normally, `onColor` when its button is checked.
QIcon makeIcon(Icon icon, const QColor &color, const QColor &onColor);
QPixmap appMarkPixmap(int size);
QIcon appIcon();
// The app icon in a rounded tile (nav rail mark).
QPixmap appMarkTile(int size);
