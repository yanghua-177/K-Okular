// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "core/annotations.h"
#include <QDateTime>
#include <QLineF>
#include <QPolygonF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace InkCut
{
using Paths = QList<QList<Okular::NormalizedPoint>>;
using Interval = std::pair<double, double>;

// Clip the parametric ink segment against the rectangular part of a sweep.
inline bool slab(double a, double delta, double low, double high, double &lo, double &hi)
{
    if (qFuzzyIsNull(delta)) {
        return a >= low && a <= high;
    }
    double first = (low - a) / delta, last = (high - a) / delta;
    if (first > last) {
        std::swap(first, last);
    }
    lo = std::max(lo, first);
    hi = std::min(hi, last);
    return lo <= hi;
}

inline QPointF pixel(const Okular::NormalizedPoint &p, const QRect &page)
{
    return page.topLeft() + QPointF(p.x * page.width(), p.y * page.height());
}

// Shapes stay editable PDF objects. Use the same outline for hit testing and preview.
inline QPainterPath shapeOutline(const Okular::Annotation *ann, const QRect &geometry, double stroke, bool &filled)
{
    QPainterPath path;
    if (ann->subType() == Okular::Annotation::AGeom) {
        const auto *geom = static_cast<const Okular::GeomAnnotation *>(ann);
        const auto bounds = geom->transformedBoundingRectangle();
        QRectF rect(geometry.x() + bounds.left * geometry.width(), geometry.y() + bounds.top * geometry.height(),
                    (bounds.right - bounds.left) * geometry.width(), (bounds.bottom - bounds.top) * geometry.height());
        const double inset = qMin(stroke / 2, qMin(rect.width(), rect.height()) / 3);
        rect.adjust(inset, inset, -inset, -inset);
        filled = geom->geometricalInnerColor().isValid() && geom->geometricalInnerColor().alpha() > 0;
        if (geom->geometricalType() == Okular::GeomAnnotation::InscribedCircle) {
            path.addEllipse(rect);
        } else {
            path.addRect(rect);
        }
        return path;
    }

    const auto *line = static_cast<const Okular::LineAnnotation *>(ann);
    QPolygonF points;
    for (const auto &point : line->transformedLinePoints()) {
        points << InkCut::pixel(point, geometry);
    }
    if (points.size() < 2) {
        return path;
    }
    path.addPolygon(points);
    if (line->lineClosed()) {
        path.closeSubpath();
        filled = line->lineInnerColor().isValid() && line->lineInnerColor().alpha() > 0;
    } else {
        using Line = Okular::LineAnnotation;
        const auto arrow = [&](const QPointF &tip, const QPointF &next, Line::TermStyle style) {
            if (style != Line::OpenArrow && style != Line::ClosedArrow) {
                return;
            }
            const QLineF axis(tip, next);
            if (axis.isNull()) {
                return;
            }
            const QPointF base = axis.pointAt(qMin(1., 6 * stroke / axis.length()));
            const QPointF wing = QPointF(-axis.dy(), axis.dx()) * (3 * stroke / axis.length());
            path.moveTo(base + wing);
            path.lineTo(tip);
            path.lineTo(base - wing);
            if (style == Line::ClosedArrow) {
                path.closeSubpath();
            }
        };
        arrow(points.first(), points.at(1), line->lineStartStyle());
        arrow(points.last(), points.at(points.size() - 2), line->lineEndStyle());
    }
    return path;
}

inline bool touches(const Okular::InkAnnotation *ink, const QRect &page, const QRectF &box)
{
    for (const auto &path : ink->transformedInkPaths()) {
        if (path.isEmpty()) {
            continue;
        }
        auto a = pixel(path.first(), page);
        if (box.contains(a)) {
            return true;
        }
        for (int i = 1; i < path.size(); ++i) {
            auto b = pixel(path.at(i), page);
            double lo = 0, hi = 1;
            if (slab(a.x(), b.x()-a.x(), box.left(), box.right(), lo, hi)
                && slab(a.y(), b.y()-a.y(), box.top(), box.bottom(), lo, hi)) {
                return true;
            }
            a = b;
        }
    }
    return false;
}

struct Sweep {
    QPointF a, b, axis;
    double length;
    QRectF bounds;
};

// Subtract the union of round-ended eraser segments. Keep every pressure band
// in the same PDF InkList, with separate subpaths on either side of each cut.
inline bool clip(const Okular::InkAnnotation *ink, const QRect &page, const QPolygonF &trace, double radius, Paths &out)
{
    QList<Sweep> sweeps;
    for (int i = 0; i < trace.size(); ++i) {
        const QPointF a = trace.at(qMax(0,i-1)), b = trace.at(i);
        const double len = QLineF(a,b).length();
        sweeps.append({a,b,len > 0 ? (b-a)/len : QPointF(),len,QRectF(a,b).normalized().adjusted(-radius,-radius,radius,radius)});
    }
    bool changed = false;
    QList<Interval> cuts;
    for (const auto &path : ink->transformedInkPaths()) {
        if (path.isEmpty()) {
            continue;
        }
        QList<Okular::NormalizedPoint> run;
        auto flush = [&] {
            if (run.size() > 1) {
                out.append(run);
            }
            run.clear();
        };
        for (int i = 0; i < qMax(1, int(path.size())-1); ++i) {
            const auto &p = path.at(i);
            const auto &q = path.at(qMin(i+1,int(path.size())-1));
            const auto a = pixel(p,page), b = pixel(q,page), d = b-a;
            const double dd = QPointF::dotProduct(d,d);
            const QRectF box = QRectF(a,b).normalized().adjusted(-0.001,-0.001,0.001,0.001);
            cuts.clear();
            for (const auto &s : std::as_const(sweeps)) {
                if (!box.intersects(s.bounds)) {
                    continue;
                }
                const auto u = a-s.a;
                if (s.length > 0) {
                    const QPointF normal(-s.axis.y(),s.axis.x());
                    double lo = 0, hi = 1;
                    if (slab(QPointF::dotProduct(u,s.axis),QPointF::dotProduct(d,s.axis),0,s.length,lo,hi)
                        && slab(QPointF::dotProduct(u,normal),QPointF::dotProduct(d,normal),-radius,radius,lo,hi)) {
                        cuts.append({lo,hi});
                    }
                }
                // The start disk is the preceding segment's end disk.
                const auto v = s.b-a;
                const double mid = dd > 0 ? QPointF::dotProduct(v,d)/dd : 0;
                const auto off = v-mid*d;
                const double h2 = radius*radius-QPointF::dotProduct(off,off);
                if (h2 >= 0) {
                    const double h = dd > 0 ? std::sqrt(h2/dd) : 1;
                    if (mid+h > 0 && mid-h < 1) {
                        cuts.append({qMax(0.,mid-h),qMin(1.,mid+h)});
                    }
                }
            }
            std::sort(cuts.begin(),cuts.end());
            auto at = [&](double t) { return Okular::NormalizedPoint(p.x+t*(q.x-p.x),p.y+t*(q.y-p.y)); };
            auto keep = [&](double lo, double hi) {
                if (run.isEmpty()) {
                    run.append(at(lo));
                }
                run.append(at(hi));
            };
            double cursor = 0;
            for (const auto &[lo,hi] : std::as_const(cuts)) {
                if (hi <= cursor || hi <= lo) {
                    continue;
                }
                changed = true;
                if (lo > cursor) {
                    keep(cursor,lo);
                }
                flush();
                cursor = hi;
            }
            if (cursor < 1) {
                keep(cursor,1);
            }
        }
        flush();
    }
    return changed;
}

inline Okular::InkAnnotation *remainder(const Okular::InkAnnotation *source, const Paths &paths, double width, double height)
{
    auto *ink = new Okular::InkAnnotation;
    ink->setInkPaths(paths);
    ink->style() = source->style();
    ink->setAuthor(source->author());
    ink->setContents(source->contents());
    ink->setCreationDate(source->creationDate());
    ink->setModificationDate(QDateTime::currentDateTime());
    ink->setFlags(source->flags() & (Okular::Annotation::DenyPrint | Okular::Annotation::FixedRotation | Okular::Annotation::FixedSize));
    double l = 1, t = 1, r = 0, b = 0;
    for (const auto &path : paths) {
        for (const auto &pt : path) {
            l = qMin(l,pt.x);
            t = qMin(t,pt.y);
            r = qMax(r,pt.x);
            b = qMax(b,pt.y);
        }
    }
    const double pad = 0.55 * source->style().width();
    const double x = pad/qMax(1.,width), y = pad/qMax(1.,height);
    ink->setBoundingRectangle({qMax(0.,l-x),qMax(0.,t-y),qMin(1.,r+x),qMin(1.,b+y)});
    return ink;
}
}
