#include "Icons.h"

#include <QCoreApplication>
#include <cmath>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRadialGradient>

namespace {

// Every glyph lives on a 24 by 24 grid with a 1.8 line, so all icons share
// the same weight and align with each other.
void drawGlyph(QPainter *p, Icon icon)
{
    const QColor ink = p->pen().color();
    switch (icon) {
    case Icon::Home: {
        QPainterPath roof;
        roof.moveTo(3.4, 11.4);
        roof.lineTo(12.0, 4.0);
        roof.lineTo(20.6, 11.4);
        p->drawPath(roof);
        QPainterPath house;
        house.moveTo(5.8, 9.8);
        house.lineTo(5.8, 20.0);
        house.lineTo(18.2, 20.0);
        house.lineTo(18.2, 9.8);
        p->drawPath(house);
        p->drawLine(QPointF(9.8, 20.0), QPointF(9.8, 14.2));
        p->drawLine(QPointF(9.8, 14.2), QPointF(14.2, 14.2));
        p->drawLine(QPointF(14.2, 14.2), QPointF(14.2, 20.0));
        break;
    }
    case Icon::Notes:
        p->drawRoundedRect(QRectF(5.0, 3.5, 14.0, 17.0), 2.5, 2.5);
        p->drawLine(QPointF(8.6, 8.2), QPointF(15.4, 8.2));
        p->drawLine(QPointF(8.6, 12.0), QPointF(15.4, 12.0));
        p->drawLine(QPointF(8.6, 15.8), QPointF(12.8, 15.8));
        break;
    case Icon::Planner:
    case Icon::Calendar: {
        p->drawRoundedRect(QRectF(3.8, 5.2, 16.4, 15.0), 2.5, 2.5);
        p->drawLine(QPointF(3.8, 10.2), QPointF(20.2, 10.2));
        p->drawLine(QPointF(8.2, 3.4), QPointF(8.2, 6.8));
        p->drawLine(QPointF(15.8, 3.4), QPointF(15.8, 6.8));
        p->save();
        p->setPen(Qt::NoPen);
        p->setBrush(ink);
        p->drawRoundedRect(QRectF(7.4, 12.8, 2.4, 2.4), 0.6, 0.6);
        p->drawRoundedRect(QRectF(10.8, 12.8, 2.4, 2.4), 0.6, 0.6);
        p->drawRoundedRect(QRectF(14.2, 12.8, 2.4, 2.4), 0.6, 0.6);
        p->drawRoundedRect(QRectF(7.4, 16.0, 2.4, 2.4), 0.6, 0.6);
        p->drawRoundedRect(QRectF(10.8, 16.0, 2.4, 2.4), 0.6, 0.6);
        p->restore();
        break;
    }
    case Icon::Pdf: {
        QPainterPath page;
        page.moveTo(5.8, 3.4);
        page.lineTo(13.6, 3.4);
        page.lineTo(18.8, 8.6);
        page.lineTo(18.8, 20.6);
        page.lineTo(5.8, 20.6);
        page.closeSubpath();
        p->drawPath(page);
        QPainterPath fold;
        fold.moveTo(13.6, 3.4);
        fold.lineTo(13.6, 8.6);
        fold.lineTo(18.8, 8.6);
        p->drawPath(fold);
        p->drawLine(QPointF(8.8, 13.4), QPointF(15.8, 13.4));
        p->drawLine(QPointF(8.8, 16.8), QPointF(13.8, 16.8));
        break;
    }
    case Icon::Calculator: {
        p->drawRoundedRect(QRectF(5.0, 3.0, 14.0, 18.0), 2.5, 2.5);
        p->drawRoundedRect(QRectF(8.0, 6.0, 8.0, 3.2), 0.8, 0.8);
        p->save();
        p->setPen(Qt::NoPen);
        p->setBrush(ink);
        p->drawEllipse(QPointF(9.2, 12.7), 1.0, 1.0);
        p->drawEllipse(QPointF(14.8, 12.7), 1.0, 1.0);
        p->drawEllipse(QPointF(9.2, 15.9), 1.0, 1.0);
        p->drawEllipse(QPointF(14.8, 15.9), 1.0, 1.0);
        p->drawEllipse(QPointF(9.2, 19.0), 1.0, 1.0);
        p->drawEllipse(QPointF(14.8, 19.0), 1.0, 1.0);
        p->restore();
        break;
    }
    case Icon::Sidebar: {
        p->drawRoundedRect(QRectF(3.4, 4.6, 17.2, 14.8), 2.4, 2.4);
        p->drawLine(QPointF(9.4, 4.6), QPointF(9.4, 19.4));
        p->drawLine(QPointF(5.6, 8.2), QPointF(7.2, 8.2));
        p->drawLine(QPointF(5.6, 12.0), QPointF(7.2, 12.0));
        p->drawLine(QPointF(5.6, 15.8), QPointF(7.2, 15.8));
        break;
    }
    case Icon::Menu:
        p->drawLine(QPointF(5.0, 7.0), QPointF(19.0, 7.0));
        p->drawLine(QPointF(5.0, 12.0), QPointF(19.0, 12.0));
        p->drawLine(QPointF(5.0, 17.0), QPointF(19.0, 17.0));
        break;
    case Icon::Plus:
        p->drawLine(QPointF(12.0, 5.4), QPointF(12.0, 18.6));
        p->drawLine(QPointF(5.4, 12.0), QPointF(18.6, 12.0));
        break;
    case Icon::Search:
        p->drawEllipse(QPointF(10.6, 10.6), 5.8, 5.8);
        p->drawLine(QPointF(14.9, 14.9), QPointF(19.4, 19.4));
        break;
    case Icon::Close:
        p->drawLine(QPointF(6.4, 6.4), QPointF(17.6, 17.6));
        p->drawLine(QPointF(17.6, 6.4), QPointF(6.4, 17.6));
        break;
    case Icon::Check: {
        QPainterPath check;
        check.moveTo(5.0, 12.4);
        check.lineTo(9.8, 17.2);
        check.lineTo(19.0, 7.0);
        p->drawPath(check);
        break;
    }
    case Icon::Clock:
        p->drawEllipse(QPointF(12.0, 12.0), 8.4, 8.4);
        p->drawLine(QPointF(12.0, 7.4), QPointF(12.0, 12.0));
        p->drawLine(QPointF(12.0, 12.0), QPointF(15.4, 14.0));
        break;
    case Icon::Folder: {
        QPainterPath folder;
        folder.moveTo(3.4, 6.6);
        folder.lineTo(9.0, 6.6);
        folder.lineTo(11.2, 9.0);
        folder.lineTo(20.6, 9.0);
        folder.lineTo(20.6, 18.6);
        folder.lineTo(3.4, 18.6);
        folder.closeSubpath();
        p->drawPath(folder);
        break;
    }
    case Icon::Sparkles: {
        QPainterPath star;
        star.moveTo(11.5, 3.4);
        star.quadTo(12.2, 9.5, 18.6, 10.4);
        star.quadTo(12.2, 11.3, 11.5, 17.6);
        star.quadTo(10.8, 11.3, 4.4, 10.4);
        star.quadTo(10.8, 9.5, 11.5, 3.4);
        p->drawPath(star);
        p->drawLine(QPointF(18.0, 15.8), QPointF(18.0, 20.0));
        p->drawLine(QPointF(16.0, 17.9), QPointF(20.0, 17.9));
        break;
    }
    case Icon::ChevronLeft:
        p->drawLine(QPointF(14.6, 5.8), QPointF(8.4, 12.0));
        p->drawLine(QPointF(8.4, 12.0), QPointF(14.6, 18.2));
        break;
    case Icon::ChevronRight:
        p->drawLine(QPointF(9.4, 5.8), QPointF(15.6, 12.0));
        p->drawLine(QPointF(15.6, 12.0), QPointF(9.4, 18.2));
        break;
    case Icon::BookOpen: {
        QPainterPath book;
        book.moveTo(12.0, 6.2);
        book.quadTo(8.6, 4.2, 4.4, 5.0);
        book.lineTo(4.4, 18.4);
        book.quadTo(8.6, 17.6, 12.0, 19.8);
        book.quadTo(15.4, 17.6, 19.6, 18.4);
        book.lineTo(19.6, 5.0);
        book.quadTo(15.4, 4.2, 12.0, 6.2);
        book.closeSubpath();
        p->drawPath(book);
        p->drawLine(QPointF(12.0, 6.2), QPointF(12.0, 19.8));
        break;
    }
    case Icon::Target:
        p->drawEllipse(QPointF(12.0, 12.0), 8.2, 8.2);
        p->drawEllipse(QPointF(12.0, 12.0), 4.6, 4.6);
        p->drawEllipse(QPointF(12.0, 12.0), 1.2, 1.2);
        break;
    case Icon::Download:
        p->drawLine(QPointF(12.0, 4.2), QPointF(12.0, 15.2));
        p->drawLine(QPointF(7.6, 11.0), QPointF(12.0, 15.4));
        p->drawLine(QPointF(16.4, 11.0), QPointF(12.0, 15.4));
        p->drawLine(QPointF(4.8, 19.6), QPointF(19.2, 19.6));
        break;
    case Icon::More:
        p->save();
        p->setPen(Qt::NoPen);
        p->setBrush(ink);
        p->drawEllipse(QPointF(6.0, 12.0), 1.4, 1.4);
        p->drawEllipse(QPointF(12.0, 12.0), 1.4, 1.4);
        p->drawEllipse(QPointF(18.0, 12.0), 1.4, 1.4);
        p->restore();
        break;

    // ---- window controls ------------------------------------------------
    case Icon::Minimize:
        p->drawLine(QPointF(6.5, 12.0), QPointF(17.5, 12.0));
        break;
    case Icon::Maximize:
        p->drawRoundedRect(QRectF(6.2, 6.2, 11.6, 11.6), 2.2, 2.2);
        break;
    case Icon::Restore: {
        QPainterPath back;
        back.moveTo(8.6, 6.2);
        back.lineTo(17.8, 6.2);
        back.lineTo(17.8, 15.4);
        p->drawPath(back);
        p->drawRoundedRect(QRectF(6.2, 8.6, 9.2, 9.2), 1.9, 1.9);
        break;
    }

    // ---- PDF editor tools and actions ------------------------------------
    case Icon::Select: {
        QPainterPath arrow;
        arrow.moveTo(6.4, 3.6);
        arrow.lineTo(18.2, 11.8);
        arrow.lineTo(12.9, 12.6);
        arrow.lineTo(16.0, 19.0);
        arrow.lineTo(13.5, 20.3);
        arrow.lineTo(10.4, 13.8);
        arrow.lineTo(6.4, 17.8);
        arrow.closeSubpath();
        p->save();
        p->setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(ink);
        p->drawPath(arrow);
        p->restore();
        break;
    }
    case Icon::Underline: {
        QPainterPath u;
        u.moveTo(7.8, 5.0);
        u.lineTo(7.8, 12.6);
        u.cubicTo(7.8, 16.4, 9.6, 18.2, 12.0, 18.2);
        u.cubicTo(14.4, 18.2, 16.2, 16.4, 16.2, 12.6);
        u.lineTo(16.2, 5.0);
        p->drawPath(u);
        p->drawLine(QPointF(7.0, 21.0), QPointF(17.0, 21.0));
        break;
    }
    case Icon::Strike: {
        QPainterPath s;
        s.moveTo(16.6, 7.2);
        s.cubicTo(15.6, 5.4, 14.0, 4.6, 12.0, 4.6);
        s.cubicTo(9.4, 4.6, 7.8, 6.0, 7.8, 8.0);
        s.cubicTo(7.8, 10.2, 9.6, 10.9, 12.0, 11.5);
        s.cubicTo(14.4, 12.1, 16.3, 12.9, 16.3, 15.3);
        s.cubicTo(16.3, 17.4, 14.4, 18.8, 11.8, 18.8);
        s.cubicTo(9.8, 18.8, 8.2, 18.0, 7.2, 16.6);
        p->drawPath(s);
        p->drawLine(QPointF(5.0, 11.6), QPointF(19.0, 11.6));
        break;
    }
    case Icon::StickyNote: {
        QPainterPath note;
        note.moveTo(5.6, 4.4);
        note.lineTo(18.4, 4.4);
        note.lineTo(18.4, 14.8);
        note.lineTo(14.0, 19.6);
        note.lineTo(5.6, 19.6);
        note.closeSubpath();
        p->drawPath(note);
        p->drawLine(QPointF(18.4, 14.8), QPointF(14.0, 14.8));
        p->drawLine(QPointF(14.0, 14.8), QPointF(14.0, 19.6));
        break;
    }
    case Icon::TextBox:
        p->drawRoundedRect(QRectF(4.4, 4.4, 15.2, 15.2), 2.4, 2.4);
        p->drawLine(QPointF(8.2, 8.2), QPointF(15.8, 8.2));
        p->drawLine(QPointF(12.0, 8.2), QPointF(12.0, 16.0));
        break;
    case Icon::Rectangle:
        p->drawRoundedRect(QRectF(4.4, 6.2, 15.2, 11.6), 1.6, 1.6);
        break;
    case Icon::Ellipse:
        p->drawEllipse(QPointF(12.0, 12.0), 7.4, 6.0);
        break;
    case Icon::Signature: {
        QPainterPath squiggle;
        squiggle.moveTo(5.0, 14.6);
        squiggle.cubicTo(6.6, 8.6, 8.6, 8.4, 9.4, 13.6);
        squiggle.cubicTo(10.0, 17.6, 11.8, 17.2, 12.6, 12.4);
        squiggle.cubicTo(13.3, 8.2, 15.2, 8.0, 16.2, 12.2);
        squiggle.cubicTo(16.8, 14.6, 18.0, 14.2, 18.8, 12.2);
        p->drawPath(squiggle);
        p->drawLine(QPointF(5.4, 19.8), QPointF(18.6, 19.8));
        break;
    }
    case Icon::Undo: {
        QPainterPath arc;
        arc.moveTo(4.6, 10.6);
        arc.lineTo(14.2, 10.6);
        arc.cubicTo(17.2, 10.6, 19.2, 12.6, 19.2, 15.2);
        arc.cubicTo(19.2, 17.8, 17.2, 19.4, 14.4, 19.4);
        arc.lineTo(10.4, 19.4);
        p->drawPath(arc);
        p->drawLine(QPointF(4.6, 10.6), QPointF(8.4, 6.8));
        p->drawLine(QPointF(4.6, 10.6), QPointF(8.4, 14.4));
        break;
    }
    case Icon::Redo: {
        QPainterPath arc;
        arc.moveTo(19.4, 10.6);
        arc.lineTo(9.8, 10.6);
        arc.cubicTo(6.8, 10.6, 4.8, 12.6, 4.8, 15.2);
        arc.cubicTo(4.8, 17.8, 6.8, 19.4, 9.6, 19.4);
        arc.lineTo(13.6, 19.4);
        p->drawPath(arc);
        p->drawLine(QPointF(19.4, 10.6), QPointF(15.6, 6.8));
        p->drawLine(QPointF(19.4, 10.6), QPointF(15.6, 14.4));
        break;
    }
    case Icon::ZoomIn:
    case Icon::ZoomOut:
        p->drawEllipse(QPointF(10.6, 10.6), 5.8, 5.8);
        p->drawLine(QPointF(14.9, 14.9), QPointF(19.4, 19.4));
        p->drawLine(QPointF(8.0, 10.6), QPointF(13.2, 10.6));
        if (icon == Icon::ZoomIn)
            p->drawLine(QPointF(10.6, 8.0), QPointF(10.6, 13.2));
        break;
    case Icon::FitWidth:
        p->drawLine(QPointF(4.6, 5.6), QPointF(4.6, 18.4));
        p->drawLine(QPointF(19.4, 5.6), QPointF(19.4, 18.4));
        p->drawLine(QPointF(8.4, 12.0), QPointF(15.6, 12.0));
        p->drawLine(QPointF(8.4, 12.0), QPointF(11.0, 9.4));
        p->drawLine(QPointF(8.4, 12.0), QPointF(11.0, 14.6));
        p->drawLine(QPointF(15.6, 12.0), QPointF(13.0, 9.4));
        p->drawLine(QPointF(15.6, 12.0), QPointF(13.0, 14.6));
        break;
    case Icon::Save:
        p->drawLine(QPointF(12.0, 4.2), QPointF(12.0, 14.6));
        p->drawLine(QPointF(7.8, 10.6), QPointF(12.0, 15.0));
        p->drawLine(QPointF(16.2, 10.6), QPointF(12.0, 15.0));
        p->drawLine(QPointF(4.8, 19.6), QPointF(19.2, 19.6));
        break;
    case Icon::SaveAs:
        p->drawRoundedRect(QRectF(4.2, 4.2, 11.6, 11.6), 2.2, 2.2);
        p->drawLine(QPointF(8.0, 19.6), QPointF(19.6, 19.6));
        p->drawLine(QPointF(19.6, 8.0), QPointF(19.6, 19.6));
        p->drawLine(QPointF(15.8, 8.0), QPointF(19.6, 8.0));
        p->drawLine(QPointF(8.0, 15.8), QPointF(8.0, 19.6));
        break;
    case Icon::OpenFolder: {
        QPainterPath folder;
        folder.moveTo(3.4, 6.6);
        folder.lineTo(9.0, 6.6);
        folder.lineTo(11.2, 9.0);
        folder.lineTo(20.6, 9.0);
        folder.lineTo(20.6, 18.6);
        folder.lineTo(3.4, 18.6);
        folder.closeSubpath();
        p->drawPath(folder);
        p->drawLine(QPointF(12.0, 16.4), QPointF(12.0, 11.4));
        p->drawLine(QPointF(12.0, 11.4), QPointF(9.8, 13.6));
        p->drawLine(QPointF(12.0, 11.4), QPointF(14.2, 13.6));
        break;
    }
    case Icon::Rotate: {
        QPainterPath arc;
        const QRectF r(4.8, 4.8, 14.4, 14.4);
        arc.arcMoveTo(r, 70);
        arc.arcTo(r, 70, 290);
        p->drawPath(arc);
        p->drawLine(QPointF(15.8, 4.0), QPointF(16.6, 7.6));
        p->drawLine(QPointF(16.6, 7.6), QPointF(13.0, 8.4));
        break;
    }
    case Icon::ArrowUp:
        p->drawLine(QPointF(12.0, 19.0), QPointF(12.0, 6.2));
        p->drawLine(QPointF(12.0, 6.2), QPointF(7.6, 10.6));
        p->drawLine(QPointF(12.0, 6.2), QPointF(16.4, 10.6));
        break;
    case Icon::ArrowDown:
        p->drawLine(QPointF(12.0, 5.0), QPointF(12.0, 17.8));
        p->drawLine(QPointF(12.0, 17.8), QPointF(7.6, 13.4));
        p->drawLine(QPointF(12.0, 17.8), QPointF(16.4, 13.4));
        break;
    case Icon::Trash:
        p->drawLine(QPointF(5.0, 7.0), QPointF(19.0, 7.0));
        p->drawLine(QPointF(9.4, 7.0), QPointF(9.4, 4.6));
        p->drawLine(QPointF(9.4, 4.6), QPointF(14.6, 4.6));
        p->drawLine(QPointF(14.6, 4.6), QPointF(14.6, 7.0));
        p->drawLine(QPointF(6.8, 7.0), QPointF(7.8, 19.8));
        p->drawLine(QPointF(17.2, 7.0), QPointF(16.2, 19.8));
        p->drawLine(QPointF(7.8, 19.8), QPointF(16.2, 19.8));
        p->drawLine(QPointF(10.2, 10.8), QPointF(10.5, 16.2));
        p->drawLine(QPointF(13.8, 10.8), QPointF(13.5, 16.2));
        break;
    case Icon::Extract:
        p->drawRoundedRect(QRectF(4.4, 3.8, 10.4, 16.4), 2.2, 2.2);
        p->drawLine(QPointF(12.4, 12.0), QPointF(20.0, 12.0));
        p->drawLine(QPointF(20.0, 12.0), QPointF(17.2, 9.2));
        p->drawLine(QPointF(20.0, 12.0), QPointF(17.2, 14.8));
        break;
    case Icon::InsertPage:
        p->drawRoundedRect(QRectF(4.4, 3.8, 15.2, 16.4), 2.2, 2.2);
        p->drawLine(QPointF(12.0, 8.2), QPointF(12.0, 15.8));
        p->drawLine(QPointF(8.2, 12.0), QPointF(15.8, 12.0));
        break;

    // ---- notes editor toolbar --------------------------------------------
    case Icon::Bold: {
        p->drawLine(QPointF(7.6, 5.2), QPointF(7.6, 18.8));
        QPainterPath top;
        top.moveTo(7.6, 5.4);
        top.lineTo(12.2, 5.4);
        top.cubicTo(15.0, 5.4, 16.4, 6.6, 16.4, 8.4);
        top.cubicTo(16.4, 10.1, 15.1, 11.3, 12.8, 11.5);
        top.lineTo(7.6, 11.5);
        p->drawPath(top);
        QPainterPath bottom;
        bottom.moveTo(7.6, 11.5);
        bottom.lineTo(13.1, 11.5);
        bottom.cubicTo(15.9, 11.5, 17.3, 12.9, 17.3, 15.1);
        bottom.cubicTo(17.3, 17.4, 15.7, 18.8, 12.7, 18.8);
        bottom.lineTo(7.6, 18.8);
        p->drawPath(bottom);
        break;
    }
    case Icon::Italic:
        p->drawLine(QPointF(9.8, 5.6), QPointF(16.0, 5.6));
        p->drawLine(QPointF(8.0, 18.4), QPointF(14.2, 18.4));
        p->drawLine(QPointF(13.8, 5.6), QPointF(10.2, 18.4));
        break;
    case Icon::Heading1:
    case Icon::Heading2:
        p->drawLine(QPointF(4.6, 5.4), QPointF(4.6, 18.8));
        p->drawLine(QPointF(10.8, 5.4), QPointF(10.8, 18.8));
        p->drawLine(QPointF(4.6, 12.0), QPointF(10.8, 12.0));
        if (icon == Icon::Heading1) {
            p->drawLine(QPointF(15.0, 8.4), QPointF(17.2, 6.2));
            p->drawLine(QPointF(17.2, 6.2), QPointF(17.2, 18.4));
            p->drawLine(QPointF(15.0, 18.4), QPointF(19.4, 18.4));
        } else {
            QPainterPath two;
            two.moveTo(14.6, 8.6);
            two.cubicTo(14.6, 6.9, 15.8, 5.8, 17.3, 5.8);
            two.cubicTo(18.9, 5.8, 20.0, 6.9, 20.0, 8.6);
            two.cubicTo(20.0, 10.2, 18.9, 11.4, 17.2, 13.0);
            two.lineTo(14.4, 15.8);
            two.lineTo(20.0, 15.8);
            two.lineTo(20.0, 18.4);
            two.lineTo(14.4, 18.4);
            p->drawPath(two);
        }
        break;
    case Icon::BulletList:
        for (qreal y : {7.0, 12.0, 17.0}) {
            p->save();
            p->setPen(Qt::NoPen);
            p->setBrush(ink);
            p->drawEllipse(QPointF(5.4, y), 1.4, 1.4);
            p->restore();
            p->drawLine(QPointF(9.6, y), QPointF(19.4, y));
        }
        break;
    case Icon::Checklist: {
        p->drawRoundedRect(QRectF(4.0, 5.2, 5.2, 5.2), 1.3, 1.3);
        p->drawRoundedRect(QRectF(4.0, 13.6, 5.2, 5.2), 1.3, 1.3);
        QPainterPath tick;
        tick.moveTo(5.3, 7.8);
        tick.lineTo(6.5, 9.0);
        tick.lineTo(8.3, 6.7);
        p->drawPath(tick);
        p->drawLine(QPointF(12.2, 7.8), QPointF(19.6, 7.8));
        p->drawLine(QPointF(12.2, 16.2), QPointF(19.6, 16.2));
        break;
    }
    case Icon::Quote: {
        QPen bar = p->pen();
        bar.setWidthF(bar.widthF() * 1.7);
        p->save();
        p->setPen(bar);
        p->drawLine(QPointF(5.4, 5.6), QPointF(5.4, 18.4));
        p->restore();
        p->drawLine(QPointF(9.6, 7.6), QPointF(19.4, 7.6));
        p->drawLine(QPointF(9.6, 12.0), QPointF(19.4, 12.0));
        p->drawLine(QPointF(9.6, 16.4), QPointF(16.0, 16.4));
        break;
    }
    case Icon::Table:
        p->drawRoundedRect(QRectF(3.6, 4.8, 16.8, 14.4), 2.2, 2.2);
        p->drawLine(QPointF(3.6, 9.6), QPointF(20.4, 9.6));
        p->drawLine(QPointF(3.6, 14.4), QPointF(20.4, 14.4));
        p->drawLine(QPointF(9.4, 4.8), QPointF(9.4, 19.2));
        p->drawLine(QPointF(14.6, 4.8), QPointF(14.6, 19.2));
        break;
    case Icon::Math: {
        QPainterPath sigma;
        sigma.moveTo(17.8, 6.0);
        sigma.lineTo(6.8, 6.0);
        sigma.lineTo(12.6, 12.0);
        sigma.lineTo(6.8, 18.0);
        sigma.lineTo(17.8, 18.0);
        p->drawPath(sigma);
        break;
    }
    case Icon::Link: {
        QPainterPath a;
        a.moveTo(10.6, 8.4);
        a.lineTo(8.4, 8.4);
        a.cubicTo(5.8, 8.4, 4.2, 10.0, 4.2, 12.0);
        a.cubicTo(4.2, 14.0, 5.8, 15.6, 8.4, 15.6);
        a.lineTo(10.6, 15.6);
        p->drawPath(a);
        QPainterPath b;
        b.moveTo(13.4, 8.4);
        b.lineTo(15.6, 8.4);
        b.cubicTo(18.2, 8.4, 19.8, 10.0, 19.8, 12.0);
        b.cubicTo(19.8, 14.0, 18.2, 15.6, 15.6, 15.6);
        b.lineTo(13.4, 15.6);
        p->drawPath(b);
        p->drawLine(QPointF(8.8, 12.0), QPointF(15.2, 12.0));
        break;
    }
    case Icon::Code:
        p->drawLine(QPointF(8.4, 7.0), QPointF(3.8, 12.0));
        p->drawLine(QPointF(3.8, 12.0), QPointF(8.4, 17.0));
        p->drawLine(QPointF(15.6, 7.0), QPointF(20.2, 12.0));
        p->drawLine(QPointF(20.2, 12.0), QPointF(15.6, 17.0));
        p->drawLine(QPointF(13.6, 5.4), QPointF(10.4, 18.6));
        break;

    // ---- PDF view modes ---------------------------------------------------
    case Icon::SinglePage:
        p->drawRoundedRect(QRectF(6.2, 3.8, 11.6, 16.4), 2.0, 2.0);
        p->drawLine(QPointF(9.2, 8.6), QPointF(14.8, 8.6));
        p->drawLine(QPointF(9.2, 12.0), QPointF(14.8, 12.0));
        p->drawLine(QPointF(9.2, 15.4), QPointF(12.8, 15.4));
        break;
    case Icon::Pages: {
        // A small grid of page thumbnails on a shelf.
        p->drawRoundedRect(QRectF(4.2, 4.2, 6.6, 6.6), 1.5, 1.5);
        p->drawRoundedRect(QRectF(13.2, 4.2, 6.6, 6.6), 1.5, 1.5);
        p->drawRoundedRect(QRectF(4.2, 13.2, 6.6, 6.6), 1.5, 1.5);
        p->drawRoundedRect(QRectF(13.2, 13.2, 6.6, 6.6), 1.5, 1.5);
        break;
    }
    case Icon::TwoPages:
        p->drawRoundedRect(QRectF(3.2, 4.8, 7.6, 14.4), 1.6, 1.6);
        p->drawRoundedRect(QRectF(13.2, 4.8, 7.6, 14.4), 1.6, 1.6);
        p->drawLine(QPointF(5.4, 8.6), QPointF(8.6, 8.6));
        p->drawLine(QPointF(5.4, 11.6), QPointF(8.6, 11.6));
        p->drawLine(QPointF(15.4, 8.6), QPointF(18.6, 8.6));
        p->drawLine(QPointF(15.4, 11.6), QPointF(18.6, 11.6));
        break;
    }
}

} // namespace

void paintIcon(QPainter *painter, const QRectF &rect, Icon icon, const QColor &color, qreal stroke)
{
    if (!painter || rect.isEmpty())
        return;
    painter->save();
    const qreal side = qMin(rect.width(), rect.height());
    painter->translate(rect.center().x() - side / 2.0, rect.center().y() - side / 2.0);
    painter->scale(side / 24.0, side / 24.0);
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color);
    pen.setWidthF(stroke);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    drawGlyph(painter, icon);
    painter->restore();
}

void drawIcon(QPainter *painter, const QRect &rect, Icon icon, const QColor &color, qreal stroke)
{
    if (!painter || rect.isEmpty())
        return;
    const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
    const quint64 key = (quint64(int(icon)) << 48) | (quint64(color.rgba()) << 16)
            | quint64(rect.width() * 8 + rect.height());
    static QHash<quint64, QPixmap> cache;
    auto it = cache.find(key);
    if (it == cache.end() || std::abs(it->devicePixelRatio() - dpr) > 0.01) {
        QPixmap pm(QSize(qRound(rect.width() * dpr), qRound(rect.height() * dpr)));
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(dpr);
        QPainter pp(&pm);
        paintIcon(&pp, QRectF(0, 0, rect.width(), rect.height()), icon, color, stroke);
        pp.end();
        it = cache.insert(key, pm);
    }
    painter->drawPixmap(rect.topLeft(), *it);
}

// Toolbar icons render on a 32 px canvas with no extra inset, so the glyph
// itself fills the requested icon size. The line is a little heavier than
// the painted line glyphs (1.95 vs 1.8 units), which keeps small toolbar
// icons readable on the laptop screen.
static constexpr int kIconCanvas = 32;
static constexpr qreal kIconStroke = 1.95;

QIcon makeIcon(Icon icon, const QColor &color)
{
    QIcon result;
    for (int scale : {1, 2}) {
        QPixmap pm(kIconCanvas * scale, kIconCanvas * scale);
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(scale);
        QPainter p(&pm);
        paintIcon(&p, QRectF(0, 0, kIconCanvas, kIconCanvas), icon, color, kIconStroke);
        p.end();
        result.addPixmap(pm);
    }
    return result;
}

QIcon makeIcon(Icon icon, const QColor &color, const QColor &onColor)
{
    QIcon result;
    for (int scale : {1, 2}) {
        for (int on = 0; on < 2; ++on) {
            QPixmap pm(kIconCanvas * scale, kIconCanvas * scale);
            pm.fill(Qt::transparent);
            pm.setDevicePixelRatio(scale);
            QPainter p(&pm);
            paintIcon(&p, QRectF(0, 0, kIconCanvas, kIconCanvas), icon, on ? onColor : color, kIconStroke);
            p.end();
            result.addPixmap(pm, QIcon::Normal, on ? QIcon::On : QIcon::Off);
        }
    }
    return result;
}

QPixmap appMarkPixmap(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF plate(0.5, 0.5, size - 1.0, size - 1.0);
    const qreal radius = size * 0.28;
    QPainterPath path;
    path.addRoundedRect(plate, radius, radius);

    QLinearGradient body(plate.topLeft(), plate.bottomRight());
    body.setColorAt(0.0, QColor(0x62, 0xAD, 0xFF));
    body.setColorAt(0.55, QColor(0x2F, 0x7C, 0xF6));
    body.setColorAt(1.0, QColor(0x1B, 0x55, 0xC8));
    p.fillPath(path, body);

    // Glass sheen along the top half.
    p.save();
    p.setClipPath(path);
    QLinearGradient sheen(plate.topLeft(), QPointF(plate.left(), plate.center().y()));
    sheen.setColorAt(0.0, QColor(255, 255, 255, 85));
    sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(plate.left(), plate.top(), plate.width(), plate.height() * 0.55), sheen);
    QRadialGradient glow(QPointF(size * 0.28, size * 0.2), size * 0.55);
    glow.setColorAt(0, QColor(255, 255, 255, 70));
    glow.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(plate, glow);
    p.restore();

    QPen rim(QColor(255, 255, 255, 90));
    rim.setWidthF(qMax(1.0, size / 44.0));
    p.setPen(rim);
    p.drawPath(path);

    // Open book / study mark.
    const qreal s = size / 24.0;
    p.setPen(QPen(QColor(255, 255, 255, 245), 1.9 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath left;
    left.moveTo(12 * s, 8.3 * s);
    left.quadTo(9.5 * s, 6.5 * s, 6.2 * s, 7.3 * s);
    left.lineTo(6.2 * s, 17.0 * s);
    left.quadTo(9.5 * s, 16.3 * s, 12 * s, 18.1 * s);
    left.quadTo(14.5 * s, 16.3 * s, 17.8 * s, 17.0 * s);
    left.lineTo(17.8 * s, 7.3 * s);
    left.quadTo(14.5 * s, 6.5 * s, 12 * s, 8.3 * s);
    left.closeSubpath();
    p.drawPath(left);
    p.drawLine(QPointF(12 * s, 8.3 * s), QPointF(12 * s, 18.1 * s));
    // Small accent bookmark ribbon.
    QPainterPath ribbon;
    ribbon.moveTo(15.2 * s, 8.1 * s);
    ribbon.lineTo(15.2 * s, 11.6 * s);
    ribbon.lineTo(16.6 * s, 10.5 * s);
    ribbon.lineTo(18.0 * s, 11.6 * s);
    ribbon.lineTo(18.0 * s, 8.1 * s);
    ribbon.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 210));
    p.drawPath(ribbon);
    p.end();
    return pm;
}

QPixmap appMarkTile(int size)
{
    const QPixmap source = appIcon().pixmap(size, size);
    if (source.isNull())
        return appMarkPixmap(size);
    // The icon already has rounded corners and a transparent margin, so the
    // nav rail mark is just the icon at the requested size.
    return source;
}

QIcon appIcon()
{
    // The rounded pixel-art owl from make_icon.py, compiled into the app so
    // the window and the dock always show the same icon.
    QIcon icon;
    if (QFileInfo::exists(QStringLiteral(":/cutefish-study.png")))
        icon = QIcon(QStringLiteral(":/cutefish-study.png"));
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("cutefish-study"));
    if (icon.isNull()) {
        const QString beside = QDir(QCoreApplication::applicationDirPath())
                .filePath(QStringLiteral("../share/icons/hicolor/256x256/apps/cutefish-study.png"));
        if (QFileInfo::exists(beside))
            icon = QIcon(beside);
    }
    if (icon.isNull()) {
        const QString local = QDir(QCoreApplication::applicationDirPath())
                .filePath(QStringLiteral("../resources/cutefish-study.png"));
        if (QFileInfo::exists(local))
            icon = QIcon(local);
    }
    if (icon.isNull()) {
        for (int s : {16, 24, 32, 48, 64, 128, 256})
            icon.addPixmap(appMarkPixmap(s));
    }
    return icon;
}
