/*
    SPDX-FileCopyrightText: 2005 Enrico Ros <eros.kde@email.it>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "annotationtools.h"

// qt / kde includes
#include <QColor>
#include <QCursor>
#include <QEvent>
#include <QMouseEvent>

// local includes
#include "core/annotations.h"
#include "core/page.h"
#include "settings.h"
#include <algorithm>
#include <cmath>
#include <numbers>

AnnotatorEngine::AnnotatorEngine(const QDomElement &engineElement)
    : m_engineElement(engineElement)
    , m_creationCompleted(false)
    , m_item(nullptr)
{
    // parse common engine attributes
    if (engineElement.hasAttribute(QStringLiteral("color"))) {
        m_engineColor = QColor(engineElement.attribute(QStringLiteral("color")));
    }

    // get the annotation element
    QDomElement annElement = m_engineElement.firstChild().toElement();
    if (!annElement.isNull() && annElement.tagName() == QLatin1String("annotation")) {
        m_annotElement = annElement;
    }
}

void AnnotatorEngine::decodeEvent(const QMouseEvent *mouseEvent, EventType *eventType, Button *button)
{
    *eventType = AnnotatorEngine::Press;
    if (mouseEvent->type() == QEvent::MouseMove) {
        *eventType = AnnotatorEngine::Move;
    } else if (mouseEvent->type() == QEvent::MouseButtonRelease) {
        *eventType = AnnotatorEngine::Release;
    }

    *button = AnnotatorEngine::None;
    const Qt::MouseButtons buttonState = (*eventType == AnnotatorEngine::Move) ? mouseEvent->buttons() : mouseEvent->button();
    if (buttonState == Qt::LeftButton) {
        *button = AnnotatorEngine::Left;
    } else if (buttonState == Qt::RightButton) {
        *button = AnnotatorEngine::Right;
    }
}

void AnnotatorEngine::decodeEvent(const QTabletEvent *tabletEvent, EventType *eventType, Button *button)
{
    switch (tabletEvent->type()) {
    case QEvent::TabletPress:
        // Tablet press event is equivalent to pressing the left mouse button
        *button = AnnotatorEngine::Left;
        *eventType = AnnotatorEngine::Press;
        break;
    case QEvent::TabletRelease:
        // Tablet release event is equivalent to releasing the left mouse button
        *button = AnnotatorEngine::Left;
        *eventType = AnnotatorEngine::Release;
        break;
    case QEvent::TabletMove:
        // Tablet events are only routed if the pen is down so
        // this is equivalent to the left mouse button being pressed
        *button = AnnotatorEngine::Left;
        *eventType = AnnotatorEngine::Move;
        break;
    default:
        Q_ASSERT(false);
        break;
    }
}

AnnotatorEngine::~AnnotatorEngine()
{
}

QCursor AnnotatorEngine::cursor() const
{
    return Qt::CrossCursor;
}

SmoothPath::SmoothPath(const QList<Okular::NormalizedPoint> &points, const QPen &pen, qreal opacity, QPainter::CompositionMode compositionMode)
    : points(points)
    , pen(pen)
    , opacity(opacity)
    , compositionMode(compositionMode)
{
}

/** SmoothPathEngine */
SmoothPathEngine::SmoothPathEngine(const QDomElement &engineElement)
    : AnnotatorEngine(engineElement)
    , compositionMode(QPainter::CompositionMode_SourceOver)
{
    // parse engine specific attributes
    if (engineElement.attribute(QStringLiteral("compositionMode"), QStringLiteral("sourceOver")) == QLatin1String("clear")) {
        compositionMode = QPainter::CompositionMode_Clear;
    }
}

QRect SmoothPathEngine::event(EventType type, Button button, Modifiers modifiers, double nX, double nY, double xScale, double yScale, const Okular::Page *page)
{
    // only proceed if pressing left button
    if (button != Left) {
        return QRect();
    }

    if (page && page->width() > 0 && page->height() > 0 && xScale > 0 && yScale > 0 && modifiers.pressure >= 0 && m_annotElement.attribute(QStringLiteral("type")) == QLatin1String("Ink")) {
        if (type == Press) {
            points.clear();
            widths.clear();
            blockBounds.clear();
            sensitivity = modifiers.fixedInk ? 0.0 : Okular::Settings::penSensitivity() / 100.0;
            roundness = Okular::Settings::penRoundness() / 100.0;
            pageWidth = page->width();
            pageHeight = page->height();
            totalRect = Okular::NormalizedRect(nX, nY, nX, nY);
        } else if (points.isEmpty()) {
            return {};
        }

        const double base = qMax(0.1, m_annotElement.attribute(QStringLiteral("width"), QStringLiteral("1")).toDouble());
        const int firstChanged = qMax(0, int(points.size()) - 2);
        const int pad = qCeil(1.5 * base * xScale / pageWidth) + 3;
        const QPointF current(nX * xScale, nY * yScale);
        QRectF dirty(current, QSizeF(1, 1));
        // At 100% retain the original curve. Above that, increase both the
        // range and the response to light pressure without saturating early.
        const double extra = qMax(0.0, sensitivity - 1.0);
        const double response = std::pow(modifiers.pressure, 1.0 / (1.0 + 0.65 * extra));
        const double target = base * (1.0 + qMin(1.0, sensitivity) * (0.48 - 0.12 * extra + (1.22 + 1.05 * extra) * response - 1.0));
        if (!points.isEmpty()) {
            const auto prev = points.constLast();
            const QPointF b(prev.x * xScale, prev.y * yScale);
            dirty |= QRectF(b, QSizeF(1, 1));
            // Keep the last accepted tip as the anchor. Subpixel motion must
            // accumulate, and synthetic corner points must not enter the filter.
            if (type == Move && !modifiers.fixedInk && QPointF::dotProduct(current - b, current - b) < 1.0) {
                const double peak = points.size() == 1 ? target : 0.60 * target + 0.40 * widths.at(widths.size() - 2);
                if (peak <= widths.constLast()) {
                    return {};
                }
                widths.last() = peak;
                // The tip width paints the entire incoming segment.
                if (points.size() > 1) {
                    const auto &a = points.at(points.size() - 2);
                    dirty |= QRectF(QPointF(a.x * xScale, a.y * yScale), QSizeF(1, 1));
                }
                return dirty.toAlignedRect().adjusted(-pad, -pad, pad, pad);
            }
            // A zero-pressure release sometimes reports the first hover coordinate.
            // Do not extend a finished stroke toward the next character.
            const bool useEnd = type != Release || modifiers.pressure > 0 || QLineF(b, current).length() <= 2.0;
            if (roundness > 0 && useEnd && points.size() >= 2 && current != b) {
                const auto prior = points.at(points.size() - 2);
                const QPointF a(prior.x * xScale, prior.y * yScale);
                const QPointF ab = b - a, bc = current - b;
                const double lenA = std::hypot(ab.x(), ab.y()), lenB = std::hypot(bc.x(), bc.y());
                const double cosine = QPointF::dotProduct(ab, bc) / qMax(1e-8, lenA * lenB);
                if (lenA > 0.05 && lenB > 0.05 && cosine < 0.998) {
                    dirty |= QRectF(a, QSizeF(1, 1));
                    const double cut = roundness * qMin(6.0, 0.48 * qMin(lenA, lenB));
                    const QPointF start = b - ab * (cut / lenA);
                    const QPointF end = b + bc * (cut / lenB);
                    const double width = widths.last();
                    if (cosine > 0.65 || cut < 0.4) {
                        const QPointF smooth = cosine > 0.65 ? b + (start + end - 2 * b) * 0.55 : (start + 2 * b + end) / 4;
                        points.last() = Okular::NormalizedPoint(smooth.x() / xScale, smooth.y() / yScale);
                    } else {
                        // Round the corner locally while leaving the current tip at full speed.
                        points.last() = Okular::NormalizedPoint(start.x() / xScale, start.y() / yScale);
                        for (int step = 1; step <= 4; ++step) {
                            const double t = step * 0.25;
                            const QPointF pt = (1 - t) * (1 - t) * start + 2 * t * (1 - t) * b + t * t * end;
                            points.append(Okular::NormalizedPoint(pt.x() / xScale, pt.y() / yScale));
                            widths.append(width);
                        }
                    }
                }
            }
            if (type == Release) {
                if (!useEnd) {
                    nX = prev.x;
                    nY = prev.y;
                } else if (current != b) {
                    points.append(Okular::NormalizedPoint(nX, nY));
                    widths.append(double(widths.constLast()));
                }
                if (points.size() == 1) {
                    // A dot needs a short segment for readers that ignore singletons.
                    points.append(Okular::NormalizedPoint(nX + (nX < 0.5 ? 0.01 : -0.01) / pageWidth, nY));
                    widths.append(double(widths.constLast()));
                }
                m_creationCompleted = true;
            }
        }
        if (type != Release) {
            const double width = widths.isEmpty() ? target : 0.60 * target + 0.40 * widths.constLast();
            if (!points.isEmpty() && points.constLast().x == nX && points.constLast().y == nY) {
                widths.last() = width;
            } else {
                points.append(Okular::NormalizedPoint(nX, nY));
                widths.append(width);
            }
        }
        totalRect.left = qMin(totalRect.left, nX);
        totalRect.right = qMax(totalRect.right, nX);
        totalRect.top = qMin(totalRect.top, nY);
        totalRect.bottom = qMax(totalRect.bottom, nY);
        // Index blocks in normalized coordinates for clipped, zoom-independent repainting.
        const QRectF bounds(dirty.x() / xScale, dirty.y() / yScale, dirty.width() / xScale, dirty.height() / yScale);
        for (int block = firstChanged / blockSize; block <= (points.size() - 1) / blockSize; ++block) {
            if (block == blockBounds.size()) {
                blockBounds.append(QRectF());
            }
            blockBounds[block] |= bounds;
        }
        const QRect region = type == Release ? totalRect.geometry(int(xScale), int(yScale)) : dirty.toAlignedRect();
        return region.adjusted(-pad, -pad, pad, pad);
    }

    // start operation
    if (type == Press && points.isEmpty()) {
        lastPoint.x = nX;
        lastPoint.y = nY;
        totalRect.left = totalRect.right = lastPoint.x;
        totalRect.top = totalRect.bottom = lastPoint.y;
        points.append(lastPoint);
    }
    // add a point to the path
    else if (type == Move && points.count() > 0) {
        // double dist = hypot( nX - points.last().x, nY - points.last().y );
        // if ( dist > 0.0001 )
        //{
        // append mouse position (as normalized point) to the list
        Okular::NormalizedPoint nextPoint = Okular::NormalizedPoint(nX, nY);
        points.append(nextPoint);
        // update total rect
        totalRect.left = qMin(totalRect.left, nX);
        totalRect.top = qMin(totalRect.top, nY);
        totalRect.right = qMax(nX, totalRect.right);
        totalRect.bottom = qMax(nY, totalRect.bottom);
        // paint the difference to previous full rect
        Okular::NormalizedRect incrementalRect;
        incrementalRect.left = qMin(nextPoint.x, lastPoint.x);
        incrementalRect.right = qMax(nextPoint.x, lastPoint.x);
        incrementalRect.top = qMin(nextPoint.y, lastPoint.y);
        incrementalRect.bottom = qMax(nextPoint.y, lastPoint.y);
        lastPoint = nextPoint;
        return incrementalRect.geometry((int)xScale, (int)yScale);
        //}
    }
    // terminate process
    else if (type == Release && points.count() > 0) {
        if (points.count() < 2) {
            points.clear();
        } else {
            m_creationCompleted = true;
        }
        return totalRect.geometry((int)xScale, (int)yScale);
    }
    return QRect();
}

void SmoothPathEngine::paint(QPainter *painter, double xScale, double yScale, const QRect &clipRect)
{
    const double penWidth = m_annotElement.attribute(QStringLiteral("width"), QStringLiteral("1")).toInt();
    const qreal opacity = m_annotElement.attribute(QStringLiteral("opacity"), QStringLiteral("1.0")).toDouble();

    if (!widths.isEmpty()) {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setOpacity(opacity);
        const double scale = xScale / pageWidth;
        const double margin = 2 + 1.5 * scale * m_annotElement.attribute(QStringLiteral("width"), QStringLiteral("1")).toDouble();
        const QRectF clip((clipRect.x() - margin) / xScale, (clipRect.y() - margin) / yScale,
                          (clipRect.width() + 2 * margin) / xScale, (clipRect.height() + 2 * margin) / yScale);
        const QColor color = m_annotElement.hasAttribute(QStringLiteral("color")) ? QColor(m_annotElement.attribute(QStringLiteral("color"))) : m_engineColor;
        for (int block = 0; block < blockBounds.size(); ++block) {
            if (!blockBounds.at(block).intersects(clip)) {
                continue;
            }
            const int begin = block * blockSize;
            const int end = qMin(begin + blockSize, int(points.size()));
            const auto &start = points.at(qMax(0, begin - 1));
            QPointF prev(start.x * xScale, start.y * yScale);
            for (int i = begin; i < end; ++i) {
                const QPointF tip(points.at(i).x * xScale, points.at(i).y * yScale);
                painter->setPen(QPen(color, widths.at(i) * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                if (i == 0) {
                    painter->drawPoint(tip);
                } else {
                    painter->drawLine(prev, tip);
                }
                prev = tip;
            }
        }
        return;
    }

    // use engine's color for painting
    const SmoothPath path(points, QPen(m_engineColor, penWidth), opacity, compositionMode);

    // draw the path
    path.paint(painter, xScale, yScale);
}

void SmoothPath::paint(QPainter *painter, double xScale, double yScale) const
{
    // draw SmoothPaths with at least 2 points
    if (points.count() > 1) {
        painter->setCompositionMode(compositionMode);
        painter->setPen(pen);
        painter->setOpacity(opacity);

        QPainterPath path;
        QList<Okular::NormalizedPoint>::const_iterator pIt = points.begin(), pEnd = points.end();
        path.moveTo(QPointF(pIt->x * xScale, pIt->y * yScale));
        ++pIt;
        for (; pIt != pEnd; ++pIt) {
            path.lineTo(QPointF(pIt->x * xScale, pIt->y * yScale));
        }
        painter->drawPath(path);
    }
}

// PDF Ink has one border width per annotation. Parallel subpaths keep a variable
// silhouette while preserving one selectable, undoable annotation per stroke.
void SmoothPathEngine::savePressurePaths(Okular::InkAnnotation *ink)
{
    const auto range = std::minmax_element(widths.cbegin(), widths.cend());
    // Leave room for a circular path even at the thinnest endpoint. Very
    // small circles collapse to jagged segments at PDF appearance precision.
    const double endWidth = qMin(widths.constFirst(), widths.constLast());
    const double narrow = qMin(*range.first, 0.72 * endWidth);
    const double wide = *range.second;
    const int bands = wide - narrow < 0.04 ? 0 : qCeil((wide - narrow) / (1.6 * narrow));
    QList<QList<Okular::NormalizedPoint>> paths;
    paths.append(points);
    for (int band = 1; band <= bands; ++band) {
        QList<Okular::NormalizedPoint> left, right;
        left.reserve(points.size());
        right.reserve(points.size());
        for (int i = 0; i < points.size(); ++i) {
            const auto &a = points.at(qMax(0, i - 1));
            const auto &b = points.at(qMin(int(points.size()) - 1, i + 1));
            const double dx = (b.x - a.x) * pageWidth, dy = (b.y - a.y) * pageHeight;
            const double k = (widths.at(i) - narrow) * band / (2 * bands * qMax(0.00001, std::hypot(dx, dy)));
            const auto &pt = points.at(i);
            left.append(Okular::NormalizedPoint(qBound(0.0, pt.x - dy * k / pageWidth, 1.0), qBound(0.0, pt.y + dx * k / pageHeight, 1.0)));
            right.append(Okular::NormalizedPoint(qBound(0.0, pt.x + dy * k / pageWidth, 1.0), qBound(0.0, pt.y - dx * k / pageHeight, 1.0)));
        }
        paths << left << right;
    }
    ink->style().setWidth(narrow);
    // PDF viewers may use miter joins. Split sharp reversals inside the same
    // annotation, so even a very tight hook cannot produce a long projecting tip.
    QList<QList<Okular::NormalizedPoint>> rounded;
    for (const auto &path : std::as_const(paths)) {
        int first = 0;
        for (int i = 1; i + 1 < path.size(); ++i) {
            const QPointF u((path[i].x - path[i - 1].x) * pageWidth, (path[i].y - path[i - 1].y) * pageHeight);
            const QPointF v((path[i + 1].x - path[i].x) * pageWidth, (path[i + 1].y - path[i].y) * pageHeight);
            if (QPointF::dotProduct(u, v) < -0.35 * std::hypot(u.x(), u.y()) * std::hypot(v.x(), v.y())) {
                rounded.append(path.mid(first, i - first + 1));
                first = i;
            }
        }
        rounded.append(path.mid(first));
    }
    // Poppler renders Ink subpaths with flat caps. Cover each endpoint with
    // concentric strokes in the same annotation, using the local pen diameter.
    // A disk also handles taps and very short segments without a tangent.
    const auto addCap = [&](const Okular::NormalizedPoint &center, double diameter) {
        constexpr int sides = 24;
        const double radius = (diameter - narrow) / 2;
        // Overlap adjacent rings by at least 20%, including the center.
        const int rings = qCeil(radius / (0.8 * narrow) + 0.5);
        for (int ring = 0; ring < rings; ++ring) {
            const double r = radius * (2 * ring + 1) / (2 * rings - 1);
            QList<Okular::NormalizedPoint> circle;
            // Repeat the first edge so flat caps leave no seam at the join.
            circle.reserve(sides + 2);
            for (int i = 0; i <= sides + 1; ++i) {
                const double angle = 2 * std::numbers::pi * i / sides;
                circle.append(Okular::NormalizedPoint(qBound(0.0, center.x + r * std::cos(angle) / pageWidth, 1.0),
                                                       qBound(0.0, center.y + r * std::sin(angle) / pageHeight, 1.0)));
            }
            rounded.append(circle);
        }
    };
    addCap(points.constFirst(), widths.constFirst());
    if (points.size() > 2 || totalRect.left != totalRect.right || totalRect.top != totalRect.bottom) {
        addCap(points.constLast(), widths.constLast());
    }
    ink->setInkPaths(rounded);
    const double x = wide / (2 * pageWidth), y = wide / (2 * pageHeight);
    ink->setBoundingRectangle(Okular::NormalizedRect(qMax(0.0, totalRect.left - x), qMax(0.0, totalRect.top - y),
                                                     qMin(1.0, totalRect.right + x), qMin(1.0, totalRect.bottom + y)));
}

QList<Okular::Annotation *> SmoothPathEngine::end()
{
    m_creationCompleted = false;

    // find out annotation's description node
    if (m_annotElement.isNull()) {
        return QList<Okular::Annotation *>();
    }

    // find out annotation's type
    Okular::Annotation *ann = nullptr;
    QString typeString = m_annotElement.attribute(QStringLiteral("type"));

    // create InkAnnotation from path
    if (typeString == QLatin1String("Ink")) {
        Okular::InkAnnotation *ia = new Okular::InkAnnotation();
        ann = ia;
        if (m_annotElement.hasAttribute(QStringLiteral("width"))) {
            ann->style().setWidth(m_annotElement.attribute(QStringLiteral("width")).toDouble());
        }
        if (!widths.isEmpty()) {
            savePressurePaths(ia);
        } else {
            ia->setInkPaths({points});
            ia->setBoundingRectangle(totalRect);
        }
    }

    // safety check
    if (!ann) {
        return QList<Okular::Annotation *>();
    }

    // set common attributes
    ann->style().setColor(m_annotElement.hasAttribute(QStringLiteral("color")) ? m_annotElement.attribute(QStringLiteral("color")) : m_engineColor);
    if (m_annotElement.hasAttribute(QStringLiteral("opacity"))) {
        ann->style().setOpacity(m_annotElement.attribute(QStringLiteral("opacity"), QStringLiteral("1.0")).toDouble());
    }

    // return annotation
    return {ann};
}

SmoothPath SmoothPathEngine::endSmoothPath()
{
    m_creationCompleted = false;

    QColor color(m_annotElement.hasAttribute(QStringLiteral("color")) ? m_annotElement.attribute(QStringLiteral("color")) : m_engineColor);

    const int width = m_annotElement.attribute(QStringLiteral("width"), QStringLiteral("2")).toInt();
    const qreal opacity = m_annotElement.attribute(QStringLiteral("opacity"), QStringLiteral("1.0")).toDouble();

    return SmoothPath(points, QPen(color, width), opacity, compositionMode);
}
